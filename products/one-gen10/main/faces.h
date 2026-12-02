/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_FACES_H
#define ONE_GEN10_FACES_H

#include "u8g2.h"

// Air quality faces for the Minimal glance views, 1-bit bitmaps.
// 0 Good, 1 Moderate, 2 Unhealthy for sensitive groups, 3 Unhealthy,
// 4 Very unhealthy, 5 Hazardous. -1 draws nothing.
inline constexpr int kFaceCount = 6;
inline constexpr int kFaceSize = 80; // bitmap width and height in pixels

// Draws face `face` centred on (cx, cy) in draw colour 1; leaves the draw
// colour at 1.
void draw_face(u8g2_t *u, int cx, int cy, int face);

#endif // ONE_GEN10_FACES_H
