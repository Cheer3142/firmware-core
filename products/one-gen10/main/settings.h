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
};

inline constexpr uint8_t kRefreshCount = 4;
inline constexpr uint16_t kRefreshSeconds[kRefreshCount] = {5, 15, 30, 60};

// Loads the stored settings; defaults for any value not stored or out of range.
Settings settings_load();
void settings_save(const Settings &s);

#endif // ONE_GEN10_SETTINGS_H
