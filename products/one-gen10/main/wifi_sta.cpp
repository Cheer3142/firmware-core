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

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#include "drivers/esp_wifi_hal.h"
#include "drivers/idf_http_server.h"
#include "hal/ble_server.h"
#include "nvs_config_store.h"
#include "services/provisioning_manager.h"
#include "services/wifi_manager.h"
#include "types/provisioning_types.h"
#include "types/wifi_types.h"

#include "board_config.h"

static constexpr const char *TAG = "wifi";

namespace {

constexpr EventBits_t kGotIpBit = BIT0;
EventGroupHandle_t s_events = nullptr;

EspWifiHal *s_hal = nullptr;
NvsConfigStore *s_creds = nullptr;
WifiManager *s_wifi = nullptr;

// BLE server for a WiFi-only provisioning session: the manager borrows one but
// never calls it, so every call reports failure and no BLE stack is linked.
class NoBleServer : public AgBleServer {
public:
  bool init(const char *) override { return false; }
  void deinit() override {}
  bool set_security(AgBleIoCapability, uint8_t) override { return false; }
  bool delete_all_bonds() override { return false; }
  AgBleGattService *add_service(const char *) override { return nullptr; }
  bool set_advertising_name(const char *) override { return false; }
  bool add_advertised_service_uuid(const char *) override { return false; }
  bool set_manufacturer_data(const uint8_t *, size_t) override { return false; }
  bool set_advertising_interval(uint32_t) override { return false; }
  bool start_advertising() override { return false; }
  bool stop_advertising() override { return false; }
  void set_connect_callback(AgBleConnectCallback) override {}
  void set_disconnect_callback(AgBleDisconnectCallback) override {}
  void set_passkey_display_callback(AgBlePasskeyDisplayCallback) override {}
  void set_auth_complete_callback(AgBleAuthCompleteCallback) override {}
};

ProvisioningManager *s_portal = nullptr;
IdfHttpServer *s_http = nullptr;
NoBleServer s_no_ble;
std::atomic<PortalState> s_portal_state{PortalState::Off};
std::atomic<bool> s_portal_active{false}; // started and not yet stopped
std::atomic<int64_t> s_join_started_us{0};  // when the current join began
std::atomic<bool> s_portal_closed{false};    // hotspot just closed, station not checked yet
char s_portal_name[32] = "";

bool portal_running() {
  const PortalState st = s_portal_state.load();
  return st == PortalState::Open || st == PortalState::Connecting || st == PortalState::Failed;
}

// The station's got-IP / disconnected callbacks. Provisioning replaces them
// while the hotspot is open, so they are installed again after it closes.
void install_station_callbacks() {
  s_wifi->set_on_got_ip([](uint32_t) { xEventGroupSetBits(s_events, kGotIpBit); });
  s_wifi->set_on_disconnected([](WifiDisconnectReason reason) {
    ESP_LOGW(TAG, "disconnected reason=%d", static_cast<int>(reason));
    xEventGroupClearBits(s_events, kGotIpBit);
  });
}

void on_portal_event(const ProvisioningEventInfo &info) {
  switch (info.event) {
  case ProvisioningEvent::Started:
    s_portal_state = PortalState::Open;
    break;
  case ProvisioningEvent::Connecting:
    s_join_started_us = esp_timer_get_time();
    s_portal_state = PortalState::Connecting;
    break;
  case ProvisioningEvent::ConnectFailed:
    s_portal_state = PortalState::Failed;
    break;
  case ProvisioningEvent::Connected:
    s_portal_state = PortalState::Connected;
    xEventGroupSetBits(s_events, kGotIpBit);
    break;
  case ProvisioningEvent::Stopped:
    s_portal_active = false;
    s_portal_closed = true;
    if (s_portal_state.load() != PortalState::Connected) {
      s_portal_state = PortalState::Closed;
    }
    install_station_callbacks();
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

  if (s_hal->init() != WifiStatus::Ok) {
    ESP_LOGE(TAG, "EspWifiHal init failed");
    return ESP_FAIL;
  }
  import_station_config();
  install_station_callbacks();

  s_wifi->set_mode(WifiMode::Sta);
  WifiStaConfig sta{}; // empty ssid: auto-connect from the saved networks
  const WifiStatus st = s_wifi->connect(sta);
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

esp_err_t wifi_sta_reconnect() {
  if (s_wifi == nullptr || portal_running()) {
    return ESP_ERR_INVALID_STATE;
  }
  WifiStaConfig sta{};
  return s_wifi->connect(sta) == WifiStatus::Ok ? ESP_OK : ESP_FAIL;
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
  wifi_ap_record_t ap = {};
  if (out == nullptr || len == 0 || !wifi_sta_connected() ||
      esp_wifi_sta_get_ap_info(&ap) != ESP_OK) {
    return false;
  }
  snprintf(out, len, "%s", reinterpret_cast<const char *>(ap.ssid));
  return true;
}

bool wifi_portal_open() {
  if (s_wifi == nullptr || s_portal_active.load()) {
    return false;
  }
  if (s_portal == nullptr) {
    s_portal = new ProvisioningManager();
    s_http = new IdfHttpServer();
    s_portal->set_on_event(on_portal_event);
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(s_portal_name, sizeof(s_portal_name), "airgradient-%02x%02x%02x%02x%02x%02x", mac[0],
             mac[1], mac[2], mac[3], mac[4], mac[5]);
  }
  ProvisioningConfig cfg = {};
  cfg.transport = ProvisioningTransport::WifiOnly;
  snprintf(cfg.ap.ssid, sizeof(cfg.ap.ssid), "%s", s_portal_name);
  cfg.overall_timeout_ms = board::kPortalTimeoutMs;
  cfg.hostname = s_portal_name;
  // The hotspot shares the radio channel with the station, so it opens on
  // the channel of the network the station is on and the station stays
  // connected; with no connection it uses channel 1.
  wifi_ap_record_t ap = {};
  if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK && ap.primary != 0) {
    cfg.ap.channel = ap.primary;
  }
  ESP_LOGI(TAG, "hotspot on channel %u", static_cast<unsigned>(cfg.ap.channel));
  s_portal_state = PortalState::Open;
  s_portal_active = true;
  if (!s_portal->start(*s_wifi, s_no_ble, *s_http, cfg)) {
    ESP_LOGE(TAG, "hotspot did not start");
    s_portal_active = false;
    s_portal_state = PortalState::Off;
    return false;
  }
  return true;
}

void wifi_portal_close() {
  if (s_portal == nullptr || !s_portal_active.load()) {
    return;
  }
  if (s_portal_state.load() == PortalState::Connecting) {
    s_hal->disconnect_sta(); // cancel the join so it does not hold the radio
  }
  s_portal->stop(); // holds about 1.5 s after Connected so the phone sees it
}

void wifi_portal_poll() {
  // Closing the hotspot switches the radio back to station only, which can
  // drop the station while no callback of ours is installed. Check the real
  // association once and reconnect if it is gone.
  if (s_portal_closed.exchange(false)) {
    wifi_ap_record_t ap = {};
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) {
      xEventGroupClearBits(s_events, kGotIpBit);
      ESP_LOGI(TAG, "station not associated after the hotspot closed, reconnecting");
      wifi_sta_reconnect();
    }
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
