/**
 * AirGradient OneOpenAir — UI model
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_UI_MODEL_H
#define OOA_UI_MODEL_H

#include <cstddef>
#include <cstdint>

#include "air_quality.h"
#include "measures_types.h"
#include "ooa_settings.h"

// Screen state and input handling, free of hardware so it can be host-tested.
namespace ui_model {

// Middle and Hold: a short and a long press of the middle pad.
enum class Input : uint8_t { Left, Middle, Right, Hold };

// Home views, in scroll order.
enum class View : uint8_t {
  Summary, // CO2 and PM2.5 side by side, the other readings below
  Co2,     // CO2 alone with its air quality level
  Pm25,    // PM2.5 alone with its air quality level
  Co2Trend,
  Pm25Trend,
  TempTrend,
  RhTrend,
  System, // serial number, model, firmware, uptime and last reset
  Count
};
inline constexpr int VIEW_COUNT = static_cast<int>(View::Count);

// The page on the screen. Touch test and Confirm open from Settings.
enum class Page : uint8_t { Home, Settings, TouchTest, Confirm };

// Settings carousels: the main items, and the items of each group.
enum class Group : uint8_t { Main, Display, Maintenance };

// Settings items. Display and Maintenance open their group; Back returns from
// a group to the main items.
enum class Item : uint8_t {
  Exit,
  Display,
  Maintenance,
  Back,
  Frontlight,
  TempUnit,
  PmUnit,
  Refresh,
  PlotSpan,
  TouchTest,     // counts the touches of each pad
  ResetSettings, // restores the default settings, after a Confirm page
};

inline constexpr int PAD_COUNT = 3; // left, middle, right

// How the panel should be updated after an input.
enum class Redraw : uint8_t { None, Partial, Fast, Full };

struct State {
  Page page = Page::Home;
  View view = View::Summary;        // Home view, kept while Settings is open
  Group group = Group::Main;        // Settings carousel on the screen
  int item = 0;                     // index of the centre item in the group's carousel
  SettingsData settings;            // copy edited by the Settings page
  int touch_counts[PAD_COUNT] = {}; // Touch test: touches since the page opened
  Item confirm_item = Item::Exit;   // the action the Confirm page asks about
  bool confirm_yes = false;         // Yes chosen on the Confirm page, else No
};

struct Result {
  Redraw redraw = Redraw::None;
  bool settings_changed = false;
  bool reset_settings = false; // Reset settings confirmed
};

// Applies one input to the state.
// Home: left and right step through the views and wrap around; middle opens
// Settings at Exit; Hold goes back to Summary with a full refresh.
// Settings: left and right scroll the carousel and wrap around. Middle on
// Exit returns Home, on a group opens it at Back, on Back returns to the main
// items at that group, on Touch test opens it, on Reset settings opens its
// Confirm page, and on a setting steps it to its next value. Hold returns
// Home.
// Touch test: each pad input counts a touch; Hold returns to Settings.
// Confirm: left chooses No, right Yes; middle applies the choice and returns
// to Settings; Hold returns Home.
Result handle(State &state, Input input);

// Name of an air quality category, for example "Moderate"; "" for Invalid.
const char *level_name(air_quality::Co2Category category);
const char *level_name(air_quality::UsAqiCategory category);

// Sensor status for the System view: "All OK", or "Check " and the sensors
// without a valid reading, for example "Check CO2, PM2.5". VOC counts as
// valid once the SGP41 reports a raw signal, before its index is ready.
void sensor_status(char *out, size_t size, const Measures &readings);

// Number of items in a group's carousel, and the item at index (wrapped).
int item_count(Group group);
Item item_at(Group group, int index);
// Index offset steps from index, wrapped into the group's carousel.
int wrap_item(Group group, int index, int offset);
// Group name shown after "Settings" in the title; "" for the main items.
const char *group_name(Group group);

// Item name, for example "Frontlight", and its current value text, for
// example "Med" or "30 s". Exit, groups and Back have no value: "".
const char *item_name(Item item);
const char *item_value(Item item, const SettingsData &settings);

// Question and detail line of the Confirm page for item.
const char *confirm_question(Item item);
const char *confirm_detail(Item item);

// Index of minutes in PLOT_SPAN_MINUTES; 0 when it is not a choice.
int plot_span_index(int minutes);

} // namespace ui_model

#endif // OOA_UI_MODEL_H
