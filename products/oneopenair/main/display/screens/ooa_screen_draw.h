/**
 * AirGradient OneOpenAir — Drawing helpers shared by the screens
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_SCREEN_DRAW_H
#define OOA_SCREEN_DRAW_H

#include <cstdint>

#include "u8g2.h"

namespace screen_draw {

// The framebuffer starts white: ink is draw colour 0, paper 1.
constexpr uint8_t INK = 0;
constexpr uint8_t PAPER = 1;
constexpr int MARGIN = 4;

inline int width(u8g2_t &r) { return u8g2_GetDisplayWidth(&r); }
inline int height(u8g2_t &r) { return u8g2_GetDisplayHeight(&r); }
inline int text_width(u8g2_t &r, const char *s) { return u8g2_GetUTF8Width(&r, s); }
inline void text(u8g2_t &r, int x, int baseline, const char *s) {
  u8g2_DrawUTF8(&r, x, baseline, s);
}
inline void text_right(u8g2_t &r, int right, int baseline, const char *s) {
  text(r, right - text_width(r, s), baseline, s);
}
inline void text_centre(u8g2_t &r, int cx, int baseline, const char *s) {
  text(r, cx - text_width(r, s) / 2, baseline, s);
}

// Transparent glyph background, ink colour.
inline void begin(u8g2_t &r) {
  u8g2_SetFontMode(&r, 1);
  u8g2_SetDrawColor(&r, INK);
}

} // namespace screen_draw

#endif // OOA_SCREEN_DRAW_H
