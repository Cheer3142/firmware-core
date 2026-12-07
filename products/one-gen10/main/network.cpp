/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "network.h"

#include <atomic>
#include <cstdio>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "services/ag_client.h"
#include "types/provisioning_types.h"

#include "board_config.h"
#include "clock.h"
#include "ota.h"
#include "readings.h"
#include "wifi_sta.h"

static constexpr const char *TAG = "net";

namespace {

constexpr uint32_t kTaskStack = 8192; // TLS HTTP client and the OTA read buffer
constexpr UBaseType_t kTaskPriority = 3;
constexpr uint32_t kTickMs = 1000;
constexpr uint32_t kRestartDelayMs = 1000;
constexpr size_t kConfigBytes = 1024;

std::atomic<NetState> s_state{NetState::Starting};
std::atomic<int> s_rssi{0};
std::atomic<bool> s_cloud{true};
std::atomic<bool> s_cloud_changed{false};

char s_serial[13] = "";
char s_config[kConfigBytes];

int64_t now_ms() { return esp_timer_get_time() / 1000; }

void log_heap(const char *when) {
  ESP_LOGI(TAG, "%s: free heap %u B, largest block %u B", when,
           static_cast<unsigned>(esp_get_free_heap_size()),
           static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
}

// Results of the last config fetch and upload; reset when the cloud is turned
// on or WiFi comes back, so the state reads Connecting until the server replies.
struct CloudResults {
  bool fetched = false;
  AgClientResult fetch = AgClientResult::Ok;
  bool posted = false;
  AgClientResult post = AgClientResult::Ok;
};

NetState cloud_state(const CloudResults &r) {
  if (r.fetched && r.fetch == AgClientResult::NotRegistered) {
    return NetState::NotRegistered;
  }
  if ((r.fetched && r.fetch != AgClientResult::Ok) || (r.posted && r.post != AgClientResult::Ok)) {
    return NetState::ServerLost;
  }
  if (r.fetched && r.posted) {
    return NetState::Ok;
  }
  return NetState::Connecting;
}

AgClientResult fetch_config(AgClient &client) {
  size_t bytes = 0;
  const AgClientResult result = client.http_fetch_config(s_config, sizeof(s_config), &bytes);
  const size_t shown = bytes < sizeof(s_config) ? bytes : sizeof(s_config);
  ESP_LOGI(TAG, "config fetch: %d, %u B: %.*s", static_cast<int>(result),
           static_cast<unsigned>(bytes), static_cast<int>(shown), s_config);
  return result;
}

AgClientResult post_measures(AgClient &client) {
  const Measures m = measures_get();
  const int rssi = s_rssi.load();
  const uint32_t boot_minutes = static_cast<uint32_t>(now_ms() / 60000);
  const AgClientResult result = client.http_post_measures(m, rssi, boot_minutes);
  ESP_LOGI(TAG, "upload: %d, rssi %d dBm, boot %u min, free heap %u B, largest block %u B",
           static_cast<int>(result), rssi, static_cast<unsigned>(boot_minutes),
           static_cast<unsigned>(esp_get_free_heap_size()),
           static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
  return result;
}

// BLE status codes the AirGradient app waits for after it sent a network.
uint8_t ble_status_for(AgClientResult fetch) {
  switch (fetch) {
  case AgClientResult::Ok:
    return ProvisioningBleStatus::SERVER_REACHABLE;
  case AgClientResult::NotRegistered:
    return ProvisioningBleStatus::NOT_REGISTERED;
  case AgClientResult::TransportError:
    return ProvisioningBleStatus::SERVER_UNREACHABLE;
  default:
    return ProvisioningBleStatus::GET_CONFIG_FAILED;
  }
}

// Joins WiFi, then runs the cloud, update and reconnect schedule once a second.
void network_task(void *) {
  const esp_err_t wifi = wifi_sta_connect_stored(board::kWifiConnectTimeoutMs);
  if (wifi == ESP_FAIL || wifi == ESP_ERR_NO_MEM) {
    ESP_LOGW(TAG, "WiFi did not start (%s), network task ends", esp_err_to_name(wifi));
    s_state = NetState::NoWifi;
    vTaskDelete(nullptr);
  }

  AgClient client;
  const bool client_ok = client.begin(s_serial, NetworkType::Wifi);
  if (!client_ok) {
    ESP_LOGE(TAG, "AgClient begin failed, no uploads");
  }

  bool first_ip = true;
  bool was_connected = false;
  bool cloud_was_on = false;
  int64_t next_cloud_ms = 0;
  int64_t next_ota_ms = 0;
  CloudResults results;

  while (true) {
    const int64_t now = now_ms();
    const bool connected = wifi_sta_connected();
    if (!connected) {
      if (was_connected) {
        ESP_LOGW(TAG, "WiFi lost");
      }
      was_connected = false;
      s_rssi = 0;
      s_state = NetState::NoWifi;
      ota_request_failed();
      wifi_sta_tick();
      vTaskDelay(pdMS_TO_TICKS(kTickMs));
      continue;
    }
    if (!was_connected) {
      was_connected = true;
      results = CloudResults{};
      next_cloud_ms = now; // report to the server as soon as WiFi is back
      s_state = s_cloud.load() ? NetState::Connecting : NetState::CloudOff;
      if (first_ip) {
        first_ip = false;
        log_heap("WiFi up");
        clock_start();
        ota_confirm_running_image();
      }
    }
    s_rssi = wifi_sta_rssi();

    // A network set up from the app or the portal: apply its cloud choice and
    // tell the app whether the server knows the device.
    bool disable_cloud = false;
    const bool joined = wifi_portal_take_joined(disable_cloud);
    if (joined) {
      s_cloud = !disable_cloud;
      s_cloud_changed = true;
      wifi_portal_send_ble_status(ProvisioningBleStatus::CONNECTING_TO_SERVER);
      next_cloud_ms = now;
    }

    // An update check asked for on the Settings screen runs now, cloud on or
    // off, unless WiFi setup is open.
    if (!wifi_portal_is_open() && ota_take_request()) {
      next_ota_ms = now + board::kOtaCheckIntervalMs;
      if (ota_check(s_serial)) {
        ESP_LOGI(TAG, "update staged, restarting");
        vTaskDelay(pdMS_TO_TICKS(kRestartDelayMs));
        esp_restart();
      }
    }

    const bool cloud = s_cloud.load() && client_ok;
    if (!cloud) {
      cloud_was_on = false;
      s_state = NetState::CloudOff;
      if (joined) {
        wifi_portal_send_ble_status(ProvisioningBleStatus::MONITOR_CONFIGURED);
      }
      vTaskDelay(pdMS_TO_TICKS(kTickMs));
      continue;
    }
    if (!cloud_was_on) {
      cloud_was_on = true;
      results = CloudResults{};
      next_cloud_ms = now;
    }

    // While WiFi setup is open the hotspot and BLE hold the heap, so the
    // scheduled fetch, upload and update check wait until it closes; only the
    // check right after a join runs, for the app's status.
    const bool setup_open = wifi_portal_is_open();
    if (joined || (!setup_open && now >= next_cloud_ms)) {
      next_cloud_ms = now + board::kCloudIntervalMs;
      results.fetch = fetch_config(client);
      results.fetched = true;
      if (joined) {
        wifi_portal_send_ble_status(ble_status_for(results.fetch));
        if (results.fetch == AgClientResult::Ok) {
          wifi_portal_send_ble_status(ProvisioningBleStatus::MONITOR_CONFIGURED);
        }
      }
      // WiFi setup may have opened during the fetch; the upload then waits
      // for the next cycle after it closes.
      if (joined || !wifi_portal_is_open()) {
        results.post = post_measures(client);
        results.posted = true;
      } else {
        next_cloud_ms = now;
      }
    }
    s_state = cloud_state(results);

    if (!setup_open && now >= next_ota_ms) {
      next_ota_ms = now + board::kOtaCheckIntervalMs;
      if (ota_check(s_serial)) {
        ESP_LOGI(TAG, "update staged, restarting");
        vTaskDelay(pdMS_TO_TICKS(kRestartDelayMs));
        esp_restart();
      }
    }
    vTaskDelay(pdMS_TO_TICKS(kTickMs));
  }
}

} // namespace

void network_start(bool offline, bool cloud) {
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(s_serial, sizeof(s_serial), "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3],
           mac[4], mac[5]);
  s_cloud = cloud;
  if (offline) {
    ESP_LOGI(TAG, "offline mode: WiFi and cloud off");
    s_state = NetState::Offline;
    ota_confirm_running_image();
    return;
  }
  xTaskCreate(network_task, "net", kTaskStack, nullptr, kTaskPriority, nullptr);
}

void network_set_cloud(bool on) {
  s_cloud = on;
  ESP_LOGI(TAG, "cloud %s", on ? "on" : "off");
}

bool network_take_cloud_change(bool &on) {
  if (!s_cloud_changed.exchange(false)) {
    return false;
  }
  on = s_cloud.load();
  return true;
}

NetState network_state() { return s_state.load(); }

NetworkStatus network_status() {
  static char ssid[33];
  NetworkStatus s;
  s.state = s_state.load();
  if (s.state == NetState::Offline) {
    return s;
  }
  s.kind = NetworkStatus::Kind::Wifi;
  s.connected = wifi_sta_ssid(ssid, sizeof(ssid));
  s.name = s.connected ? ssid : "";
  s.rssi = s.connected ? s_rssi.load() : 0;
  return s;
}
