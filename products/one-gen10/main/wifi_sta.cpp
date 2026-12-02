/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "wifi_sta.h"

#include <cstdio>
#include <cstring>

#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#include "drivers/esp_wifi_hal.h"
#include "nvs_config_store.h"
#include "services/wifi_manager.h"
#include "types/wifi_types.h"

static constexpr const char *TAG = "wifi";

namespace {

constexpr EventBits_t kGotIpBit = BIT0;
EventGroupHandle_t s_events = nullptr;

EspWifiHal *s_hal = nullptr;
NvsConfigStore *s_creds = nullptr;
WifiManager *s_wifi = nullptr;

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

  s_wifi->set_on_got_ip([](uint32_t) { xEventGroupSetBits(s_events, kGotIpBit); });
  s_wifi->set_on_disconnected([](WifiDisconnectReason reason) {
    ESP_LOGW(TAG, "disconnected reason=%d", static_cast<int>(reason));
    xEventGroupClearBits(s_events, kGotIpBit);
  });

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
  if (s_wifi == nullptr) {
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
