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

enum class Screen : uint8_t { Home, Settings, SetupChoice, WifiSetup, Confirm, Status, TouchTest };
// Hold: the middle pad kept touched for board::kPadHoldMs.
enum class Input : uint8_t { Left, Middle, Right, Hold };

// Settings items. The carousel shows kMainItems, or the items of the group
// opened from it (Display, Network, Maintenance).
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
  Layout, // Full or Simple
  Wifi,  // Online, or Offline (WiFi and cloud off), shown as Connection
  Cloud, // AirGradient server connection
  WifiSetup,
  PadLeds,        // pad LED timeout: Always, 10 s, 30 s, 60 s
  Display,         // opens the Display items
  Network,        // opens the Network items
  Maintenance,    // opens the Maintenance items
  Back,           // leaves a group for the main items; shown as "Settings"
  TouchTest,      // counts the touches of each pad
  Co2Calibration, // baseline calibration to 400 ppm
  FirmwareUpdate, // update check now
  Co2Abc,         // S8 automatic baseline calibration period
  PmUnit,         // PM2.5 in ug/m3 or US AQI
  ResetSettings,  // erases WiFi and settings, then restarts
  Count
};
inline constexpr int kItemCount = static_cast<int>(Item::Count);

// Carousel order of the main Settings items and of each group.
inline constexpr Item kMainItems[] = {Item::Exit, Item::Display, Item::Network,
                                      Item::Maintenance};
inline constexpr Item kDisplayItems[] = {
    Item::Back,    Item::Theme,    Item::Layout,  Item::Frontlight, Item::LedBar,
    Item::LedLevel, Item::PadLeds, Item::Alert,   Item::TempUnit,   Item::PmUnit,
    Item::Refresh, Item::PlotSpan};
inline constexpr Item kNetworkItems[] = {Item::Back, Item::WifiSetup, Item::Wifi, Item::Cloud};
inline constexpr Item kMaintenanceItems[] = {Item::Back,           Item::FirmwareUpdate,
                                             Item::Co2Calibration, Item::Co2Abc,
                                             Item::TouchTest,      Item::ResetSettings};
inline constexpr int kMainCount = sizeof(kMainItems) / sizeof(kMainItems[0]);
inline constexpr int kDisplayCount = sizeof(kDisplayItems) / sizeof(kDisplayItems[0]);
inline constexpr int kNetworkCount = sizeof(kNetworkItems) / sizeof(kNetworkItems[0]);
inline constexpr int kMaintenanceCount = sizeof(kMaintenanceItems) / sizeof(kMaintenanceItems[0]);

// The carousel shown on the Settings screen.
enum class Group : uint8_t { Main, Display, Network, Maintenance };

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
  int item = 0;              // centre slot of the carousel, index into its list
  Group group = Group::Main; // the carousel shown
  bool setup_hotspot = false; // WiFi setup over the hotspot, else over BLE (app);
                              // also the choice on the SetupChoice page
  Item confirm_item = Item::Exit; // the change the Confirm page asks about
  bool confirm_yes = false;        // Yes highlighted, else No
  Item status_item = Item::Exit;   // the action the Status page follows
  int touch_counts[3] = {};        // Touch test: left, middle, right
  Settings settings;
};

struct Result {
  Redraw redraw = Redraw::None;
  bool settings_changed = false;
  bool open_portal = false;   // start WiFi setup (State::setup_hotspot picks how)
  bool close_portal = false;  // stop it
  bool switch_portal = false; // stop it and start the other way
  bool restart = false;      // offline mode changed: save and restart
  bool start_calibration = false; // start a CO2 baseline calibration
  bool leave_calibration = false; // left its Status page: cancel it if still waiting
  bool start_update = false;      // check for a firmware update now
  bool factory_reset = false;     // erase WiFi and settings, then restart
};

// Home: left / right step through the views and wrap around; middle opens
// Settings. Settings: left / right scroll the carousel and wrap around; middle
// changes the centre item's value, returns to the Home view on Exit, opens
// the Display, Network or Maintenance items (Back returns to the main ones), or opens
// a page to choose App or Hotspot on WiFi setup: left picks App (the
// default), right Hotspot, middle opens the WiFi setup page that way (nothing
// opens in offline mode). On that page left / right switch between the app
// and the hotspot, middle closes setup and returns to Settings. Changing
// offline mode asks for a restart. WiFi, Cloud and Layout ask first on a Confirm
// page: left picks No (the default), right picks Yes, middle applies the
// choice and returns to Settings. CO2 calibration and Firmware update ask the
// same way, then open a Status page that follows the action; middle there
// returns to Settings while the action goes on; leaving the CO2 calibration
// page, also with Hold, cancels a calibration still counting down. Reset
// settings asks, then restores the defaults. Factory reset asks, then
// resets. Touch test opens a page that counts each pad's touches; Hold leaves
// it for Settings. Pages opened from a group return to it. Hold
// on any other page goes back to the Home view (closing WiFi setup, dropping
// an open Confirm); Hold on Home goes back to the first view (Summary) with a
// full refresh.
Result handle(State &state, Input input);

// True for the items that change only after a Confirm page.
bool needs_confirm(Item item);

// Question and detail line of the Confirm page for `item` with the current
// settings, e.g. "Enable offline mode?" / "WiFi and cloud off. The monitor
// restarts.".
const char *confirm_question(Item item, const Settings &s);
const char *confirm_detail(Item item, const Settings &s);

// Number of items in the carousel shown, and the item at `index` of it.
int item_count(const State &state);
// Title of the carousel shown: "Settings", "Display", "Network" or "Maintenance".
const char *group_title(const State &state);
Item item_at(const State &state, int index);

// Item index offset steps from `item`, wrapped into a carousel of `count`.
int wrap(int item, int offset, int count);

// Whether a Home view is in the scroll order. Score is only there while the
// LED bar shows GO IAQS, as is the score on Summary.
bool view_shown(View view, const Settings &s);

// View offset steps from `view`, wrapped into the Home views shown.
View wrap_view(View view, int offset, const Settings &s);

const char *item_name(Item item);
// Current value text of an item ("Med", "\xc2\xb0" "C", "30 s", ...); empty
// for Exit, Factory reset, Back and the groups, which show their name only.
const char *item_value(Item item, const Settings &s);

// Air quality level (1-based) from the LED bar ranges: CO2 1..9, PM2.5 1..10.
int co2_step(int ppm);
int pm25_step(float ugm3);
const char *co2_band_name(int step);
const char *pm25_band_name(int step);

// Face (0 Good .. 5 Hazardous) for a level, by its LED colour: green, yellow,
// orange, red, purple, purple and red. -1 for no level (step 0).
int co2_face(int step);
int pm25_face(int step);

// Alert grade of a face: 0 below Unhealthy, 1 Unhealthy, 2 Very unhealthy,
// 3 Hazardous. -1 (no level) gives -1. Used for PM2.5.
int alert_grade(int face);

// Alert grade of a CO2 level step: 0 up to To be avoided (2000 ppm), 1
// Unhealthy, 2 Very unhealthy. -1 for no level (step 0).
int co2_alert_grade(int step);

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

// Temperature with one decimal.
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
