/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "settings.h"

#include "esp_log.h"
#include "nvs.h"

#include "frontlight.h"

static constexpr const char *TAG = "settings";

namespace {

constexpr const char *kNamespace = "ui";
constexpr const char *kKeyFrontlight = "frontlight";
constexpr const char *kKeyFahrenheit = "fahrenheit";
constexpr const char *kKeyRefresh = "refresh";
constexpr const char *kKeyDark = "dark";
constexpr const char *kKeySpan = "span";
constexpr const char *kKeyMinimal = "minimal";
constexpr const char *kKeyOffline = "offline";
constexpr const char *kKeyCloud = "cloud";
constexpr const char *kKeyLedMode = "led_mode";
constexpr const char *kKeyLedLevel = "led_level";
constexpr const char *kKeyAlert = "alert";
constexpr const char *kKeyPadLed = "pad_led";
constexpr const char *kKeyAbc = "abc";
constexpr const char *kKeyUsAqi = "us_aqi";

uint8_t get_u8(nvs_handle_t h, const char *key, uint8_t fallback, uint8_t limit) {
  uint8_t v = fallback;
  if (nvs_get_u8(h, key, &v) != ESP_OK || v >= limit) {
    return fallback;
  }
  return v;
}

} // namespace

Settings settings_load() {
  Settings s;
  nvs_handle_t h;
  if (nvs_open(kNamespace, NVS_READONLY, &h) != ESP_OK) {
    return s;
  }
  s.frontlight = get_u8(h, kKeyFrontlight, s.frontlight, kFrontlightLevels);
  s.fahrenheit = get_u8(h, kKeyFahrenheit, 0, 2) != 0;
  s.refresh_idx = get_u8(h, kKeyRefresh, s.refresh_idx, kRefreshCount);
  s.dark = get_u8(h, kKeyDark, 0, 2) != 0;
  s.span_idx = get_u8(h, kKeySpan, s.span_idx, kSpanCount);
  s.minimal = get_u8(h, kKeyMinimal, 0, 2) != 0;
  s.offline = get_u8(h, kKeyOffline, 0, 2) != 0;
  s.cloud = get_u8(h, kKeyCloud, 1, 2) != 0;
  s.led_mode = get_u8(h, kKeyLedMode, s.led_mode, kLedModeCount);
  s.led_level = get_u8(h, kKeyLedLevel, s.led_level, kLedLevelCount);
  s.alert = get_u8(h, kKeyAlert, 1, 2) != 0;
  s.pad_led_idx = get_u8(h, kKeyPadLed, s.pad_led_idx, kPadLedCount);
  s.abc_idx = get_u8(h, kKeyAbc, s.abc_idx, kAbcCount);
  s.us_aqi = get_u8(h, kKeyUsAqi, 0, 2) != 0;
  nvs_close(h);
  return s;
}

void settings_save(const Settings &s) {
  nvs_handle_t h;
  if (nvs_open(kNamespace, NVS_READWRITE, &h) != ESP_OK) {
    ESP_LOGW(TAG, "NVS open failed, settings not saved");
    return;
  }
  nvs_set_u8(h, kKeyFrontlight, s.frontlight);
  nvs_set_u8(h, kKeyFahrenheit, s.fahrenheit ? 1 : 0);
  nvs_set_u8(h, kKeyRefresh, s.refresh_idx);
  nvs_set_u8(h, kKeyDark, s.dark ? 1 : 0);
  nvs_set_u8(h, kKeySpan, s.span_idx);
  nvs_set_u8(h, kKeyMinimal, s.minimal ? 1 : 0);
  nvs_set_u8(h, kKeyOffline, s.offline ? 1 : 0);
  nvs_set_u8(h, kKeyCloud, s.cloud ? 1 : 0);
  nvs_set_u8(h, kKeyLedMode, s.led_mode);
  nvs_set_u8(h, kKeyLedLevel, s.led_level);
  nvs_set_u8(h, kKeyAlert, s.alert ? 1 : 0);
  nvs_set_u8(h, kKeyPadLed, s.pad_led_idx);
  nvs_set_u8(h, kKeyAbc, s.abc_idx);
  nvs_set_u8(h, kKeyUsAqi, s.us_aqi ? 1 : 0);
  if (nvs_commit(h) != ESP_OK) {
    ESP_LOGW(TAG, "NVS commit failed");
  }
  nvs_close(h);
}

void settings_erase() {
  nvs_handle_t h;
  if (nvs_open(kNamespace, NVS_READWRITE, &h) != ESP_OK) {
    return;
  }
  if (nvs_erase_all(h) != ESP_OK || nvs_commit(h) != ESP_OK) {
    ESP_LOGW(TAG, "NVS erase failed");
  }
  nvs_close(h);
}
