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

enum class Screen : uint8_t { Home, Settings, WifiSetup };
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
  Wifi,  // offline mode: WiFi Off
  Cloud, // AirGradient server connection
  WifiSetup,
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
  bool setup_hotspot = false; // WiFi setup over the hotspot, else over BLE (app)
  Settings settings;
};

struct Result {
  Redraw redraw = Redraw::None;
  bool settings_changed = false;
  bool open_portal = false;   // start WiFi setup (State::setup_hotspot picks how)
  bool close_portal = false;  // stop it
  bool switch_portal = false; // stop it and start the other way
  bool restart = false;      // offline mode changed: save and restart
};

// Home: left / right step through the views and wrap around; middle opens
// Settings. Settings: left / right scroll the carousel and wrap around; middle
// changes the centre item's value, returns to the Home view on Exit, or opens
// the WiFi setup page on WiFi setup (setup over BLE for the app first, nothing
// opens while WiFi is off). On that page left / right switch between the app
// and the hotspot, middle closes setup and returns to Settings. Turning WiFi
// on or off asks for a restart.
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

// Plot time axis in clock time. Times are seconds since 1970-01-01 in local
// time (UTC plus the offset).
// Tick step for a plot span: 15 min (1 h), 6 h (24 h), 1 day (7 d).
int clock_tick_step(int span_idx);
// Ticks on multiples of step_s after now_local - span_s and up to now_local,
// oldest first; returns how many were written (at most max).
int clock_ticks(int64_t now_local, int span_s, int step_s, int64_t *out, int max);
// "HH:MM" for steps under a day, the weekday ("Mon") otherwise.
void clock_tick_label(char *out, size_t len, int64_t tick_local, int step_s);
// Seconds to add to the UTC instant utc to get local time, given the local
// clock time at that instant.
int utc_offset_s(int64_t utc, int local_hour, int local_min, int local_sec);

} // namespace ui_model

#endif // ONE_GEN10_UI_MODEL_H
