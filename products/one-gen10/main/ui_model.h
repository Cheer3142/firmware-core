/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_UI_MODEL_H
#define ONE_GEN10_UI_MODEL_H

#include <cstddef>
#include <cstdint>

#include "readings.h"
#include "settings.h"

// Screen state and pad handling, free of hardware so it can be host-tested.
namespace ui_model {

enum class Screen : uint8_t { Home, Settings };
enum class Input : uint8_t { Left, Middle, Right };

// Settings carousel items, in scroll order.
enum class Item : uint8_t {
  Exit,
  Frontlight,
  TempUnit,
  Refresh,
  PlotSpan,
  Theme,
  Layout,
  Count
};
inline constexpr int kItemCount = static_cast<int>(Item::Count);

// Home views, in scroll order.
enum class View : uint8_t {
  Summary,
  Co2,
  Pm25,
  Co2Trend,
  Pm25Trend,
  TempTrend,
  RhTrend,
  System,
  Count
};
inline constexpr int kViewCount = static_cast<int>(View::Count);

// How the panel should be updated after an input.
enum class Redraw : uint8_t { None, Partial, Fast, Full };

struct State {
  Screen screen = Screen::Home;
  View view = View::Summary; // Home view, kept while Settings is open
  int item = 0;              // centre slot of the carousel
  Settings settings;
};

struct Result {
  Redraw redraw = Redraw::None;
  bool settings_changed = false;
};

// Home: left / right step through the views and wrap around; middle opens
// Settings. Settings: left / right scroll the carousel and wrap around; middle
// changes the centre item's value, or returns to the Home view on Exit.
Result handle(State &state, Input input);

// Item index offset steps from `item`, wrapped into the carousel.
int wrap(int item, int offset);

// View offset steps from `view`, wrapped into the Home views.
View wrap_view(View view, int offset);

const char *item_name(Item item);
// Current value text of an item ("Med", "\xc2\xb0" "C", "30 s", ...).
const char *item_value(Item item, const Settings &s);

// Air quality level (1-based) from the LED bar ranges: CO2 1..9, PM2.5 1..10.
int co2_step(int ppm);
int pm25_step(float ugm3);
const char *co2_band_name(int step);
const char *pm25_band_name(int step);

// Face (0 Good .. 5 Hazardous) for a level, by its LED colour: green, yellow,
// orange, red, purple, purple-red. -1 for no level (step 0).
int co2_face(int step);
int pm25_face(int step);

// Temperature for the reading strip: one decimal between -10 and 100,
// otherwise a whole number, so the text fits the cell.
void format_temp(char *out, size_t len, float temp);

// System page sensor line: "All OK", or "Check " and every sensor that is
// missing or not reading. The SGP41 counts once found, as its VOC and NOx
// indexes stay 0 while the algorithm warms up.
void sensor_status(char *out, size_t len, const Readings &r);

} // namespace ui_model

#endif // ONE_GEN10_UI_MODEL_H
