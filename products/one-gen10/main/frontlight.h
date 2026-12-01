/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_FRONTLIGHT_H
#define ONE_GEN10_FRONTLIGHT_H

#include <cstdint>

// Frontlight levels: 0 Off, 1 Low, 2 Med, 3 High.
inline constexpr uint8_t kFrontlightLevels = 4;

bool frontlight_init();
void frontlight_set(uint8_t level);

#endif // ONE_GEN10_FRONTLIGHT_H
