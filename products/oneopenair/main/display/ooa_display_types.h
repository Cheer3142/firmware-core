/**
 * AirGradient OneOpenAir — Display types
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_DISPLAY_TYPES_H
#define OOA_DISPLAY_TYPES_H

#include <cstdint>
#include <variant>

#include "measures_types.h"
#include "ooa_types.h"

enum class Screen : uint8_t {
  Summary,    // CO2 and PM2.5 side by side, the other readings below
  Co2Glance,  // CO2 alone with its air quality level
  Pm25Glance, // PM2.5 alone with its air quality level
  Co2Trend,   // CO2 over the plot span
  Pm25Trend,  // PM2.5 over the plot span
  TempTrend,  // temperature over the plot span
  RhTrend,    // humidity over the plot span
  System,     // serial number, model, firmware, uptime and last reset
  Settings,   // the Settings carousel
  TouchTest,  // the touches of each pad since the page opened
  Confirm,    // a question with No and Yes
};

// How the panel shows a frame, weakest first.
enum class Refresh : uint8_t {
  Partial, // differential against the image on the glass, no flash
  Fast,    // whole panel once, one flash
  Full,    // full waveform, flickers, clears afterimages
};

// Points of a trend view, oldest first. A point is the value times
// 10^decimals; GAP marks a bucket without samples.
struct Plot {
  static constexpr int POINTS = 180;
  static constexpr int16_t GAP = INT16_MIN;
  int16_t points[POINTS] = {};
  uint8_t count = 0;
  uint8_t decimals = 0;
  uint16_t axis_step = 1; // axis limits are multiples of this, in shown units
  uint16_t span_min = 60; // time from the oldest point to now, in minutes
};

// The Settings carousel: the centre item and its neighbours. Names and
// values are string literals; an empty value shows the name alone.
struct SettingsCarousel {
  static constexpr int SLOTS = 3; // previous, centre, next
  const char *group = "";         // shown as "Settings > group"; "" on the main items
  const char *names[SLOTS] = {"", "", ""};
  const char *values[SLOTS] = {"", "", ""};
  bool back[SLOTS] = {}; // the item returns to the main items: drawn after a chevron
  uint8_t position = 0;  // centre item, from 0
  uint8_t count = 0;
};

// The Touch test page: the touches of the left, middle and right pad.
struct TouchTestData {
  static constexpr int PADS = 3;
  int counts[PADS] = {};
};

// A Confirm page. Texts are string literals.
struct ConfirmData {
  const char *group = "";    // shown as "Settings > group"
  const char *item = "";     // the item asked about, top right
  const char *question = ""; // for example "Reset settings?"
  const char *detail = "";   // what the action does
  bool yes = false;          // Yes chosen, else No
};

// Data only some screens show, one kind per screen.
struct GlanceData {
  const char *level = ""; // air quality level name; a string literal
};
struct TrendData {
  Plot plot;
};
struct SystemData {
  DeviceInfo device;
  uint32_t uptime_min = 0;
  char sensors[48] = ""; // "All OK", or "Check " and the sensors to check
};
// Position of the current view among the Home views, for the marks at the
// top of each Home screen. The other screens ignore it.
struct ViewMarks {
  uint8_t current = 0;
  uint8_t count = 1;
};

// Summary needs no data beyond the readings: std::monostate.
using ScreenData = std::variant<std::monostate, GlanceData, TrendData, SystemData, SettingsCarousel,
                                TouchTestData, ConfirmData>;

// What a screen shows.
struct DisplayValues {
  Screen screen;
  Measures readings;
  ViewMarks marks;         // Home screens only
  bool fahrenheit = false; // temperatures in °F, else °C
  bool us_aqi = false;     // PM2.5 as US AQI, else µg/m³
  // The data of the glance, trend, System, Settings, Touch test or Confirm
  // screen.
  ScreenData data;
};

// How and when the next frame is drawn.
struct RefreshRequest {
  // Interval updates ask for partial; RefreshPolicy makes it full when needed.
  Refresh refresh = Refresh::Partial;
  // Shown without waiting for the refresh interval.
  bool immediate = false;
};

// Copied by value from the UI manager through the orchestrator to the
// display worker.
struct DisplayUpdate {
  DisplayValues values;
  RefreshRequest refresh;
};

#endif // OOA_DISPLAY_TYPES_H
