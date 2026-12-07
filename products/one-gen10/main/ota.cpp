/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ota.h"

#include <atomic>

#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"

#include "backends/esp/esp_ota_image_writer.h"
#include "backends/wifi/wifi_http_ota_source.h"
#include "services/ota_updater.h"
#include "types/ota_types.h"

#include "board_config.h"

static constexpr const char *TAG = "ota";

namespace {

std::atomic<bool> s_requested{false};
std::atomic<UpdateStage> s_stage{UpdateStage::Idle};
std::atomic<uint8_t> s_percent{0};

UpdateStage stage_of(OtaState state) {
  switch (state) {
  case OtaState::Downloading:
    return UpdateStage::Downloading;
  case OtaState::Applying:
    return UpdateStage::Applying;
  case OtaState::Done:
    return UpdateStage::Done;
  case OtaState::Skipped:
    return UpdateStage::UpToDate;
  case OtaState::Failed:
    return UpdateStage::Failed;
  default:
    return UpdateStage::Checking;
  }
}

} // namespace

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
  updater.set_on_progress([](const OtaProgress &p) {
    s_percent = p.percent;
    s_stage = stage_of(p.state);
  });
  s_percent = 0;
  s_stage = UpdateStage::Checking;
  const OtaStatus status = updater.run();
  ESP_LOGI(TAG, "update check: %d", static_cast<int>(status));
  return status == OtaStatus::Ok;
}

void ota_request() {
  s_percent = 0;
  s_stage = UpdateStage::Waiting;
  s_requested = true;
}

bool ota_take_request() { return s_requested.exchange(false); }

void ota_request_failed() {
  if (s_requested.exchange(false)) {
    s_stage = UpdateStage::NoWifi;
  }
}

UpdateStatus ota_status() { return {s_stage.load(), s_percent.load()}; }
