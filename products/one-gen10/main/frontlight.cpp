/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "frontlight.h"

#include "driver/ledc.h"
#include "esp_log.h"

#include "board_config.h"

static constexpr const char *TAG = "frontlight";

namespace {

constexpr ledc_mode_t kMode = LEDC_LOW_SPEED_MODE;
constexpr ledc_timer_t kTimer = LEDC_TIMER_0;
constexpr ledc_channel_t kChannel = LEDC_CHANNEL_0;
// 10-bit duty for Off / Low / Med / High: 0, 5, 10 and 15 %. The light is
// already bright at the low end of the duty range.
constexpr uint32_t kDuty[kFrontlightLevels] = {0, 51, 102, 153};

bool s_ok = false;

} // namespace

bool frontlight_init() {
  ledc_timer_config_t timer = {};
  timer.speed_mode = kMode;
  timer.duty_resolution = LEDC_TIMER_10_BIT;
  timer.timer_num = kTimer;
  timer.freq_hz = board::kFrontlightPwmHz;
  timer.clk_cfg = LEDC_AUTO_CLK;
  ledc_channel_config_t ch = {};
  ch.gpio_num = board::kFrontlightGpio;
  ch.speed_mode = kMode;
  ch.channel = kChannel;
  ch.timer_sel = kTimer;
  ch.duty = 0;
  s_ok = ledc_timer_config(&timer) == ESP_OK && ledc_channel_config(&ch) == ESP_OK;
  if (!s_ok) {
    ESP_LOGE(TAG, "LEDC init failed");
  }
  return s_ok;
}

void frontlight_set(uint8_t level) {
  if (!s_ok || level >= kFrontlightLevels) {
    return;
  }
  ledc_set_duty(kMode, kChannel, kDuty[level]);
  ledc_update_duty(kMode, kChannel);
}
