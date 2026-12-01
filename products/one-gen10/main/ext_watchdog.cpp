/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ext_watchdog.h"

#include "airgradient_watchdog.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "native_gpio.h"

#include "board_config.h"

static constexpr const char *TAG = "wdg";

namespace {

void feed_task(void *) {
  while (true) {
    vTaskDelay(pdMS_TO_TICKS(board::kExtWatchdogFeedMs));
    watchdog::feed(gpio::native::hal, board::kExtWatchdogGpio);
  }
}

} // namespace

void ext_watchdog_start() {
  if (!watchdog::init(gpio::native::hal, board::kExtWatchdogGpio)) {
    ESP_LOGE(TAG, "external watchdog GPIO%d init failed", board::kExtWatchdogGpio);
    return;
  }
  watchdog::feed(gpio::native::hal, board::kExtWatchdogGpio);
  xTaskCreate(feed_task, "ext_wdg", 2048, nullptr, 5, nullptr);
}
