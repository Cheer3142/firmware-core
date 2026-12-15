/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_EPAPER_H
#define ONE_GEN10_EPAPER_H

#include "u8g2.h"

// GDEY0213B74 (SSD1680) e-paper, 122 x 250 visible, drawn as a 250 x 122
// landscape u8g2 canvas (1 = ink).
namespace epaper {

inline constexpr int kWidth = 250;
inline constexpr int kHeight = 122;

enum class Refresh {
  Full,    // GC waveform, ~2 s, flickers, clears afterimages
  Fast,    // whole panel once, ~1 s, one flash
  Partial, // differential against the image on the glass, no flash
};

// Binds the pins and the SPI bus. False if the panel does not answer.
bool init();

// The canvas to draw the next frame on.
u8g2_t *canvas();

// Sends the canvas to the panel. inverted swaps ink and paper. A partial or
// fast refresh is promoted to a full one before any image is on the glass,
// after a failed refresh, and 3 minutes after the last full one, to clear
// afterimages.
bool show(Refresh mode, bool inverted);

} // namespace epaper

#endif // ONE_GEN10_EPAPER_H
