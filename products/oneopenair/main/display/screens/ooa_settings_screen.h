/**
 * AirGradient OneOpenAir — Settings screen
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_SETTINGS_SCREEN_H
#define OOA_SETTINGS_SCREEN_H

#include "display/ooa_display_types.h"
#include "u8g2.h"

// The Settings carousel: the title and position, the previous, centre and
// next items with their values, and the pad legend.
void draw_settings_screen(u8g2_t &renderer, const DisplayValues &values);

// Touch test: the Settings title with the item at the top right, a cell per
// pad with its touch count, and how to leave.
void draw_touch_test_screen(u8g2_t &renderer, const DisplayValues &values);

// Confirm: the Settings title with the item at the top right, the question
// and what it means, No and Yes with the chosen one filled, and the pad legend.
void draw_confirm_screen(u8g2_t &renderer, const DisplayValues &values);

#endif // OOA_SETTINGS_SCREEN_H
