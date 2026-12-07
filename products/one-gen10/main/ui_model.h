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

enum class Screen : uint8_t { Home, Settings, SetupChoice, WifiSetup, Confirm };
// Hold: the middle pad kept touched for board::kPadHoldMs.
enum class Input : uint8_t { Left, Middle, Right, Hold };

// Settings carousel items, in scroll order.
enum class Item : uint8_t {
  Exit,
  Frontlight,
  LedBar,
  LedLevel,
  Alert, // blink and show Summary when CO2 or PM2.5 turns unhealthy
  TempUnit,
  Refresh,
  PlotSpan,
  Theme,
  Layout,
  Wifi,  // offline mode (WiFi and cloud off), shown as Connection
  Cloud, // AirGradient server connection
  WifiSetup,
  Count
};
inline constexpr int kItemCount = static_cast<int>(Item::Count);

// Home views, in scroll order.
enum class View : uint8_t {
  Summary,
  Score, // GO IAQS Score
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
  bool setup_hotspot = false; // WiFi setup over the hotspot, else over BLE (app);
                              // also the choice on the SetupChoice page
  Item confirm_item = Item::Exit; // the change the Confirm page asks about
  bool confirm_yes = false;        // Yes highlighted, else No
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
// a page to choose App or Hotspot on WiFi setup: left picks App (the
// default), right Hotspot, middle opens the WiFi setup page that way (nothing
// opens in offline mode). On that page left / right switch between the app
// and the hotspot, middle closes setup and returns to Settings. Changing
// offline mode asks for a restart. WiFi, Cloud and Layout ask first on a Confirm
// page: left picks No (the default), right picks Yes, middle applies the
// choice and returns to Settings. Hold on any other page goes back to the Home
// view (closing WiFi setup, dropping an open Confirm); Hold on Home goes back
// to the first view (Summary).
Result handle(State &state, Input input);

// True for the items that change only after a Confirm page.
bool needs_confirm(Item item);

// Question and detail line of the Confirm page for `item` with the current
// settings, e.g. "Enable offline mode?" / "WiFi and cloud off. The monitor
// restarts.".
const char *confirm_question(Item item, const Settings &s);
const char *confirm_detail(Item item, const Settings &s);

// Item index offset steps from `item`, wrapped into the carousel.
int wrap(int item, int offset);

// Whether a Home view is in the scroll order. Score is left out while the
// LED bar shows GO IAQS: Summary shows the score then.
bool view_shown(View view, const Settings &s);

// View offset steps from `view`, wrapped into the Home views shown.
View wrap_view(View view, int offset, const Settings &s);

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

// Alert grade of a face: 0 below Unhealthy, 1 Unhealthy, 2 Very unhealthy,
// 3 Hazardous. -1 (no level) gives -1.
int alert_grade(int face);

// Alert grade last seen per metric.
struct AlertState {
  int co2 = 0;
  int pm25 = 0;
};

// Bits of alert_update's result: the metric that rose.
inline constexpr int kAlertCo2 = 1;
inline constexpr int kAlertPm25 = 2;

// Records the current grades; -1 (no reading) keeps the last one. Returns
// kAlertCo2 and / or kAlertPm25 for each metric that rose from grade 0 to 1 or
// more (Unhealthy or worse), so the Home view flashes it; 0 when none did.
int alert_update(AlertState &s, int co2_grade, int pm25_grade);

// GO IAQS Score (GO AQS white paper v1.0, breakpoints from goaqs.org): an
// integer from 10 (best) to 0 (worst). A sub-score rounds the concentration to
// a whole number, maps it linearly within its band onto the index (Good 0-2,
// Moderate 3-6, Unhealthy 7-10), rounds the index and subtracts it from 10.
// Below the lowest breakpoint gives 10, above the highest 0.
int goiaqs_pm25(float ugm3);
int goiaqs_co2(int ppm);

// Overall score from the sub-scores (-1 for a missing reading): the worst one;
// when two or more are present, all equal and 7 or less, one lower. -1 when
// none is present.
int goiaqs_score(const int *subs, int n);

// Category of a score: "Good" (A, 10-8), "Moderate" (B, 7-4) or "Unhealthy"
// (Z, 3-0).
const char *goiaqs_category(int score);
char goiaqs_letter(int score);

// Summary slot the GO IAQS score takes while the LED bar shows GO IAQS:
// 0 (CO2) or 1 (PM2.5), whichever sub-score is better (a missing one counts
// as best); on a tie the previous slot, else PM2.5. -1 when both are
// missing. The reading it replaces moves to the bottom row.
int goiaqs_summary_slot(int pm_sub, int co2_sub, int previous);

// LED bar, as on the gen 9 ONE: the level of the chosen metric fills LEDs from
// the last index down (one LED per level, nine at most), and LED 0 shows a
// connection problem. WiFi setup replaces the bar with its own pattern.
inline constexpr int kLedCount = 11;

struct Rgb {
  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;
  bool operator==(const Rgb &o) const { return r == o.r && g == o.g && b == o.b; }
};

enum class LedStatus : uint8_t {
  None,
  WifiLost,      // LED 0 red
  ServerLost,    // LED 0 orange
  NotRegistered, // LED 0 violet
  SetupOpen,     // WiFi setup waiting: middle LED blue
  SetupJoining,  // joining the network: one white LED running along the bar
  SetupJoined,   // joined: all white
  SetupFailed,   // could not join: all red
  ServerConnecting, // WiFi up, first server reply pending: one green LED running
  ServerOk,         // the server replied: all green
  ServerFailed,     // the server could not be reached: all orange
  Unregistered,     // the server does not know the device: all violet
};

struct LedInput {
  uint8_t mode = kLedModeCo2; // kLedModeOff, kLedModeCo2, kLedModePm25 or kLedModeGoIaqs
  bool co2_ok = false;
  int co2 = 0;
  bool pm_ok = false;
  float pm25 = 0;
  LedStatus status = LedStatus::None;
  int tick = 0; // advances once per update; drives the running LED
};

// Fills out[0 .. kLedCount - 1] with the colour of each LED, black for off.
void led_bar_frame(const LedInput &in, Rgb out[kLedCount]);

// Network state as the LED bar sees it (mirrors NetState in network.h).
enum class LedNet : uint8_t {
  Starting,      // joining WiFi
  Offline,
  NoWifi,
  CloudOff,
  Connecting,    // WiFi up, no server reply yet
  NotRegistered,
  ServerLost,
  Ok,
};

// How long the result of a connection step stays on the whole bar.
inline constexpr uint32_t kLedResultMs = 3000;

// Connection sequence of the gen 9 ONE: a white LED runs while WiFi joins and
// a green one while the server is reached; the result then fills the whole
// bar for kLedResultMs (red: WiFi failed, green: server ok, orange: server
// failed, violet: not registered) before the level bar returns.
struct LedSequence {
  LedNet last = LedNet::Starting;
  LedStatus result = LedStatus::None;
  uint32_t result_until_ms = 0;
};

// Status for the LED bar at now_ms, given the network state.
LedStatus led_sequence_status(LedSequence &seq, LedNet net, uint32_t now_ms);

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
