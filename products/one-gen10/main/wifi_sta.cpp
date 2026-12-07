/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "wifi_sta.h"

#include <atomic>
#include <cstdio>
#include <cstring>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#include "drivers/esp_wifi_hal.h"
#include "drivers/idf_http_server.h"
#include "drivers/nimble_ble_server.h"
#include "nvs_config_store.h"
#include "services/provisioning_manager.h"
#include "nvs.h"
#include "services/wifi_credential_store.h"
#include "services/wifi_manager.h"
#include "services/wifi_station_service.h"
#include "types/provisioning_types.h"
#include "types/wifi_types.h"

#include "esp_app_desc.h"

#include "board_config.h"

static constexpr const char *TAG = "wifi";

namespace {

constexpr EventBits_t kGotIpBit = BIT0;
EventGroupHandle_t s_events = nullptr;

EspWifiHal *s_hal = nullptr;
NvsConfigStore *s_creds = nullptr;
WifiManager *s_wifi = nullptr;
WifiStationService *s_station = nullptr;

ProvisioningManager *s_portal = nullptr;
IdfHttpServer *s_http = nullptr;
NimbleBleServer *s_ble = nullptr;
std::atomic<bool> s_joined{false};        // joined from the hotspot or BLE, not yet taken
std::atomic<bool> s_join_disable_cloud{false};
std::atomic<PortalState> s_portal_state{PortalState::Off};
std::atomic<bool> s_portal_active{false}; // started and not yet stopped
std::atomic<int64_t> s_join_started_us{0};  // when the current join began
std::atomic<bool> s_portal_closed{false};    // hotspot just closed, station not checked yet
char s_portal_name[32] = "";
std::atomic<SetupMode> s_mode{SetupMode::App};
std::atomic<bool> s_switching{false}; // closing to open the other way

uint32_t now_ms() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

// Associated with an IP, from the driver and WifiManager, not from callbacks:
// WiFi setup replaces the station callbacks while it is open.
bool station_up() {
  wifi_ap_record_t ap = {};
  return esp_wifi_sta_get_ap_info(&ap) == ESP_OK &&
         s_wifi->status_snapshot().sta_state == WifiStaState::GotIp;
}

void on_portal_event(const ProvisioningEventInfo &info) {
  switch (info.event) {
  case ProvisioningEvent::Started:
    s_portal_state = PortalState::Open;
    break;
  case ProvisioningEvent::Connecting:
    s_join_started_us = esp_timer_get_time();
    s_join_disable_cloud = info.data.disable_cloud;
    s_portal_state = PortalState::Connecting;
    break;
  case ProvisioningEvent::ConnectFailed:
    s_portal_state = PortalState::Failed;
    break;
  case ProvisioningEvent::Connected:
    s_portal_state = PortalState::Connected;
    s_joined = true;
    xEventGroupSetBits(s_events, kGotIpBit);
    break;
  case ProvisioningEvent::Stopped:
    s_portal_active = false;
    s_portal_closed = true;
    if (s_switching.load()) {
      // keep the page state: the other way opens on the next poll
    } else if (s_portal_state.load() != PortalState::Connected) {
      s_portal_state = PortalState::Closed;
    }
    s_station->release(now_ms(), station_up());
    break;
  }
  ESP_LOGI(TAG, "hotspot state=%d", static_cast<int>(s_portal_state.load()));
}

// Station config esp_wifi loaded from its own NVS storage at esp_wifi_init().
// False when there is none.
bool read_esp_wifi_station_config(char (&ssid)[33], char (&password)[65]) {
  wifi_config_t stored = {};
  if (esp_wifi_get_config(WIFI_IF_STA, &stored) != ESP_OK) {
    return false;
  }
  std::memcpy(ssid, stored.sta.ssid, sizeof(stored.sta.ssid));
  std::memcpy(password, stored.sta.password, sizeof(stored.sta.password));
  return ssid[0] != '\0';
}

// Copies the station config already in NVS into the WifiManager list, once:
// only while that list is empty.
void import_station_config() {
  if (s_wifi->has_saved_networks()) {
    return;
  }
  char ssid[33] = {};
  char password[65] = {};
  if (!read_esp_wifi_station_config(ssid, password)) {
    ESP_LOGW(TAG, "no saved network");
    return;
  }
  const WifiStatus st = s_wifi->add_network(ssid, password);
  ESP_LOGI(TAG, "station config imported: status=%d", static_cast<int>(st));
  std::memset(password, 0, sizeof(password));
}

} // namespace

esp_err_t wifi_sta_connect_stored(uint32_t timeout_ms) {
  s_events = xEventGroupCreate();
  if (s_events == nullptr) {
    return ESP_ERR_NO_MEM;
  }
  s_hal = new EspWifiHal();
  s_creds = new NvsConfigStore(WIFI_CREDS_NVS_NAMESPACE);
  s_wifi = new WifiManager(*s_hal, *s_creds);
  s_station = new WifiStationService(*s_wifi, WifiStationService::Config{board::kWifiReconnectMs});
  s_station->set_on_change([](bool connected) {
    if (connected) {
      xEventGroupSetBits(s_events, kGotIpBit);
    } else {
      xEventGroupClearBits(s_events, kGotIpBit);
    }
  });

  if (s_hal->init() != WifiStatus::Ok) {
    ESP_LOGE(TAG, "EspWifiHal init failed");
    return ESP_FAIL;
  }
  import_station_config();

  const WifiStatus st = s_station->start(now_ms());
  if (st == WifiStatus::NotFound) {
    return ESP_ERR_NOT_FOUND;
  }
  if (st != WifiStatus::Ok) {
    ESP_LOGE(TAG, "connect failed: %d", static_cast<int>(st));
    return ESP_FAIL;
  }
  return wifi_sta_wait_ip(timeout_ms) ? ESP_OK : ESP_ERR_TIMEOUT;
}

bool wifi_sta_connected() {
  return s_events != nullptr && (xEventGroupGetBits(s_events) & kGotIpBit) != 0;
}

void wifi_sta_tick() {
  if (s_station != nullptr) {
    s_station->tick(now_ms());
  }
}

int wifi_sta_rssi() {
  if (s_station == nullptr || !wifi_sta_connected()) {
    return 0;
  }
  return s_station->snapshot().rssi;
}

bool wifi_sta_wait_ip(uint32_t timeout_ms) {
  if (s_events == nullptr) {
    return false;
  }
  const EventBits_t bits =
      xEventGroupWaitBits(s_events, kGotIpBit, pdFALSE, pdTRUE, pdMS_TO_TICKS(timeout_ms));
  return (bits & kGotIpBit) != 0;
}

bool wifi_sta_ssid(char *out, size_t len) {
  if (out == nullptr || len == 0 || s_station == nullptr || !wifi_sta_connected()) {
    return false;
  }
  const WifiStatusSnapshot snap = s_station->snapshot();
  if (snap.ssid[0] == '\0') {
    return false;
  }
  snprintf(out, len, "%s", snap.ssid);
  return true;
}

bool wifi_portal_open(SetupMode mode) {
  if (s_wifi == nullptr || s_portal_active.load()) {
    return false;
  }
  if (s_portal == nullptr) {
    s_portal = new ProvisioningManager();
    s_http = new IdfHttpServer();
    s_ble = new NimbleBleServer();
    s_portal->set_on_event(on_portal_event);
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(s_portal_name, sizeof(s_portal_name), "airgradient-%02x%02x%02x%02x%02x%02x", mac[0],
             mac[1], mac[2], mac[3], mac[4], mac[5]);
  }
  ProvisioningConfig cfg = {};
  // One way at a time: BLE and the hotspot together leave too little heap.
  cfg.transport =
      mode == SetupMode::Hotspot ? ProvisioningTransport::WifiOnly : ProvisioningTransport::BleOnly;
  s_mode = mode;
  snprintf(cfg.ap.ssid, sizeof(cfg.ap.ssid), "%s", s_portal_name);
  cfg.overall_timeout_ms = board::kPortalTimeoutMs;
  cfg.hostname = s_portal_name;
  cfg.ble.device_name = "AirGradient";
  cfg.ble.model_name = board::kModel;
  cfg.ble.serial_number = s_portal_name + std::strlen("airgradient-");
  cfg.ble.firmware_version = esp_app_get_description()->version;
  // The hotspot shares the radio channel with the station, so it opens on
  // the channel of the network the station is on and the station stays
  // connected; with no connection it uses channel 1.
  wifi_ap_record_t ap = {};
  if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK && ap.primary != 0) {
    cfg.ap.channel = ap.primary;
  }
  ESP_LOGI(TAG, "WiFi setup over %s, channel %u", mode == SetupMode::Hotspot ? "hotspot" : "BLE",
           static_cast<unsigned>(cfg.ap.channel));
  s_portal_state = PortalState::Open;
  s_portal_active = true;
  s_station->hold(); // WiFi setup owns the radio until it stops
  if (!s_portal->start(*s_wifi, *s_ble, *s_http, cfg)) {
    ESP_LOGE(TAG, "hotspot did not start");
    s_portal_active = false;
    s_portal_state = PortalState::Off;
    s_station->release(now_ms(), station_up());
    return false;
  }
  ESP_LOGI(TAG, "WiFi setup open: free heap %u B, largest block %u B",
           static_cast<unsigned>(esp_get_free_heap_size()),
           static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
  return true;
}

namespace {

void stop_portal() {
  if (s_portal == nullptr || !s_portal_active.load()) {
    return;
  }
  if (s_portal_state.load() == PortalState::Connecting) {
    s_hal->disconnect_sta(); // cancel the join so it does not hold the radio
  }
  s_portal->stop(); // holds about 1.5 s after Connected so the phone sees it
}

} // namespace

void wifi_portal_close() {
  s_switching = false;
  stop_portal();
}

void wifi_portal_poll() {
  if (s_switching.load() && !s_portal_active.load()) {
    // The station is checked when this session stops.
    s_portal_closed = false;
    s_switching = false;
    wifi_portal_open(s_mode.load());
    return;
  }
  // Closing the hotspot switches the radio back to station only, which can
  // drop the station while no callback of ours is installed. Check the real
  // association once and reconnect if it is gone.
  if (s_portal_closed.exchange(false) && !station_up()) {
    ESP_LOGI(TAG, "station not associated after the hotspot closed, reconnecting");
    s_station->release(now_ms(), false);
  }
  if (s_portal == nullptr || s_portal_state.load() != PortalState::Connecting) {
    return;
  }
  const int64_t waited_us = esp_timer_get_time() - s_join_started_us.load();
  if (waited_us < static_cast<int64_t>(board::kPortalJoinTimeoutMs) * 1000) {
    return;
  }
  ESP_LOGW(TAG, "join timed out after %u ms", static_cast<unsigned>(waited_us / 1000));
  s_hal->disconnect_sta();
  s_portal->handle_wifi_disconnected(); // Connecting -> waiting, ConnectFailed
}

PortalState wifi_portal_state() { return s_portal_state.load(); }

const char *wifi_portal_name() { return s_portal_name; }

bool wifi_portal_take_joined(bool &disable_cloud) {
  if (!s_joined.exchange(false)) {
    return false;
  }
  disable_cloud = s_join_disable_cloud.load();
  return true;
}

void wifi_portal_send_ble_status(uint8_t code) {
  if (s_portal == nullptr || !s_portal_active.load()) {
    return;
  }
  s_portal->send_ble_status(code);
}

bool wifi_portal_is_open() { return s_portal_active.load() || s_switching.load(); }

void wifi_portal_switch(SetupMode mode) {
  s_mode = mode;
  if (!s_portal_active.load()) {
    wifi_portal_open(mode);
    return;
  }
  s_switching = true;
  stop_portal();
}

SetupMode wifi_portal_mode() { return s_mode.load(); }

bool wifi_portal_switching() { return s_switching.load(); }

void wifi_forget_all() {
  WifiStatus st = WifiStatus::Failed;
  if (s_wifi != nullptr) {
    st = s_wifi->clear_networks();
  } else {
    NvsConfigStore store(WIFI_CREDS_NVS_NAMESPACE);
    WifiCredentialStore creds(store);
    st = creds.clear();
  }
  // esp_wifi_restore() needs esp_wifi started; offline, erase its namespace.
  esp_err_t err = esp_wifi_restore();
  if (err != ESP_OK) {
    nvs_handle_t h;
    err = nvs_open("nvs.net80211", NVS_READWRITE, &h);
    if (err == ESP_OK) {
      err = nvs_erase_all(h);
      if (err == ESP_OK) {
        err = nvs_commit(h);
      }
      nvs_close(h);
    }
  }
  ESP_LOGI(TAG, "saved networks cleared: %d, station config: %s", static_cast<int>(st),
           esp_err_to_name(err));
}
