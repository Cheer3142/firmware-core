/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ota.h"

#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"

#include "backends/esp/esp_ota_image_writer.h"
#include "backends/wifi/wifi_http_ota_source.h"
#include "services/ota_updater.h"
#include "types/ota_types.h"

#include "board_config.h"

static constexpr const char *TAG = "ota";

// An image staged by OTA boots as ESP_OTA_IMG_PENDING_VERIFY and is rolled
// back on the next reset unless it is marked valid.
void ota_confirm_running_image() {
  const esp_partition_t *running = esp_ota_get_running_partition();
  esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
  if (running == nullptr || esp_ota_get_state_partition(running, &state) != ESP_OK ||
      state != ESP_OTA_IMG_PENDING_VERIFY) {
    return;
  }
  const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
  ESP_LOGI(TAG, "image marked valid: %s", esp_err_to_name(err));
}

bool ota_check(const char *serial) {
  const OtaRequest request{serial, esp_app_get_description()->version, board::kOtaDomain};
  WifiHttpOtaSource source(request);
  EspOtaImageWriter writer;
  OtaUpdater updater(source, writer);
  const OtaStatus status = updater.run();
  ESP_LOGI(TAG, "update check: %d", static_cast<int>(status));
  return status == OtaStatus::Ok;
}
