/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_SETTINGS_H
#define ONE_GEN10_SETTINGS_H

#include <cstdint>

// User settings changed on the Settings screen, kept in NVS namespace "ui".
struct Settings {
  uint8_t frontlight = 0;  // 0 Off .. 3 High
  bool fahrenheit = false; // temperature unit
  uint8_t refresh_idx = 2; // index into kRefreshSeconds
  bool dark = false;       // white ink on black
  uint8_t span_idx = 1;    // plot span, index into kSpanSeconds
  bool minimal = false;    // Minimal layout: less text, other summary design
  bool offline = false;    // offline mode: WiFi and the cloud stay off
  bool cloud = true;       // upload to and config from the AirGradient server
  uint8_t led_mode = 1;    // LED bar: index into kLedModeCount (Off, CO2, PM2.5)
  uint8_t led_level = 2;   // LED bar brightness: index into kLedBrightness
};

// LED bar modes, in the order the Settings item cycles them.
inline constexpr uint8_t kLedModeOff = 0;
inline constexpr uint8_t kLedModeCo2 = 1;
inline constexpr uint8_t kLedModePm25 = 2;
inline constexpr uint8_t kLedModeCount = 3;

// LED bar brightness: Low, Med, High on the WS2812 0..255 scale. High stays at
// half scale: eleven LEDs at full draw about 660 mA.
inline constexpr uint8_t kLedLevelCount = 3;
inline constexpr uint8_t kLedBrightness[kLedLevelCount] = {16, 48, 128};

inline constexpr uint8_t kRefreshCount = 4;
inline constexpr uint16_t kRefreshSeconds[kRefreshCount] = {5, 15, 30, 60};

// Plot spans: 1 h, 24 h, 7 d.
inline constexpr uint8_t kSpanCount = 3;
inline constexpr uint32_t kSpanSeconds[kSpanCount] = {3600, 86400, 604800};

// Loads the stored settings; defaults for any value not stored or out of range.
Settings settings_load();
void settings_save(const Settings &s);

#endif // ONE_GEN10_SETTINGS_H
