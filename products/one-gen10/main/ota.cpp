/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ota.h"

#include <cstdio>

#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "backends/esp/esp_ota_image_writer.h"
#include "backends/wifi/wifi_http_ota_source.h"
#include "services/ota_updater.h"
#include "types/ota_types.h"

#include "board_config.h"
#include "clock.h"
#include "wifi_sta.h"

static constexpr const char *TAG = "ota";

namespace {

constexpr uint32_t kTaskStack = 8192; // HTTP client and the OTA read buffer
constexpr UBaseType_t kTaskPriority = 3;
constexpr uint32_t kRestartDelayMs = 1000;

// Waits until the station has an IP, starting a new connect attempt every
// board::kWifiReconnectMs (none while the WiFi setup hotspot is open).
void wait_for_wifi() {
  while (!wifi_sta_wait_ip(board::kWifiReconnectMs)) {
    wifi_sta_reconnect();
  }
}

// An image staged by OTA boots as ESP_OTA_IMG_PENDING_VERIFY and is rolled
// back on the next reset unless it is marked valid.
void confirm_running_image() {
  const esp_partition_t *running = esp_ota_get_running_partition();
  esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
  if (running == nullptr || esp_ota_get_state_partition(running, &state) != ESP_OK ||
      state != ESP_OTA_IMG_PENDING_VERIFY) {
    return;
  }
  const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
  ESP_LOGI(TAG, "image marked valid: %s", esp_err_to_name(err));
}

// One update check. On OtaStatus::Ok the new image is staged as the boot
// partition.
OtaStatus check_once(const char *serial) {
  const OtaRequest request{serial, esp_app_get_description()->version, board::kOtaDomain};
  WifiHttpOtaSource source(request);
  EspOtaImageWriter writer;
  OtaUpdater updater(source, writer);
  return updater.run();
}

void ota_task(void *) {
  const esp_err_t wifi = wifi_sta_connect_stored(board::kWifiConnectTimeoutMs);
  if (wifi == ESP_FAIL || wifi == ESP_ERR_NO_MEM) {
    ESP_LOGW(TAG, "WiFi did not start (%s), no update checks", esp_err_to_name(wifi));
    vTaskDelete(nullptr);
  }
  // With no saved network this waits until one is set up on the hotspot.
  wait_for_wifi();
  ESP_LOGI(TAG, "WiFi up, free heap %u B, largest block %u B",
           static_cast<unsigned>(esp_get_free_heap_size()),
           static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
  clock_start();
  confirm_running_image();

  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char serial[13];
  snprintf(serial, sizeof(serial), "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3],
           mac[4], mac[5]);

  while (true) {
    wait_for_wifi();
    const OtaStatus status = check_once(serial);
    ESP_LOGI(TAG, "update check: %d", static_cast<int>(status));
    if (status == OtaStatus::Ok) {
      ESP_LOGI(TAG, "update staged, restarting");
      vTaskDelay(pdMS_TO_TICKS(kRestartDelayMs));
      esp_restart();
    }
    vTaskDelay(pdMS_TO_TICKS(board::kOtaCheckIntervalMs));
  }
}

} // namespace

void ota_start() { xTaskCreate(ota_task, "ota", kTaskStack, nullptr, kTaskPriority, nullptr); }
