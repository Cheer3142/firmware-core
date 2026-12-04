/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_LED_BAR_H
#define ONE_GEN10_LED_BAR_H

#include <cstdint>

#include "ui_model.h"

// WS2812 LED bar (ui_model::kLedCount LEDs) on board::kLedBarGpio, driven by RMT.

// Reserves the RMT channel and turns every LED off. False on failure; the
// other calls then do nothing.
bool led_bar_init();

// Sends colours (full scale) scaled by brightness (0..255). Skips the write
// when neither changed since the last call.
void led_bar_show(const ui_model::Rgb colours[ui_model::kLedCount], uint8_t brightness);

#endif // ONE_GEN10_LED_BAR_H
