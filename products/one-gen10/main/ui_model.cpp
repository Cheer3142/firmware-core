/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ui_model.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "frontlight.h"

namespace ui_model {
namespace {

constexpr const char *kFrontlightNames[kFrontlightLevels] = {"Off", "Low", "Med", "High"};
constexpr const char *kRefreshNames[kRefreshCount] = {"5 s", "15 s", "30 s", "60 s"};
constexpr const char *kSpanNames[kSpanCount] = {"1 h", "24 h", "7 d"};
constexpr const char *kLedModeNames[kLedModeCount] = {"Off", "CO2", "PM2.5", "GO IAQS"};
constexpr const char *kLedLevelNames[kLedLevelCount] = {"Low", "Med", "High", "Max"};
constexpr const char *kPadLedNames[kPadLedCount] = {"Always on", "10 s", "30 s", "60 s"};
constexpr const char *kAbcNames[kAbcCount] = {"1 day",   "8 days",   "30 days",
                                              "90 days", "180 days", "Off"};

// Upper limits of each level (inclusive), from the AirGradient LED bar
// documentation; above the last limit is the last level.
constexpr int kCo2Limits[] = {600, 800, 1000, 1250, 1500, 1750, 2000, 3000};
constexpr float kPm25Limits[] = {5, 9, 20, 35.4f, 45, 55.4f, 100, 125.4f, 225.4f};
constexpr int kCo2Levels = sizeof(kCo2Limits) / sizeof(kCo2Limits[0]) + 1;    // 9
constexpr int kPm25Levels = sizeof(kPm25Limits) / sizeof(kPm25Limits[0]) + 1; // 10

// Level names per LED level: the CO2 category, and the US AQI category of
// PM2.5. Each category ends on a level limit.
constexpr const char *kCo2Names[kCo2Levels] = {
    "Excellent",     "Excellent",     "Acceptable", "Not ideal",     "Not ideal",
    "To be avoided", "To be avoided", "Unhealthy",  "Very unhealthy"};
constexpr const char *kPm25Names[kPm25Levels] = {
    "Good",      "Good",      "Moderate",       "Moderate",       "Unhealthy (sensitive)",
    "Unhealthy (sensitive)",  "Unhealthy",      "Unhealthy",      "Very unhealthy",
    "Hazardous"};

Redraw change(Item item, Settings &s) {
  switch (item) {
  case Item::Frontlight:
    s.frontlight = static_cast<uint8_t>((s.frontlight + 1) % kFrontlightLevels);
    return Redraw::Partial;
  case Item::LedBar:
    s.led_mode = static_cast<uint8_t>((s.led_mode + 1) % kLedModeCount);
    return Redraw::Partial;
  case Item::LedLevel:
    s.led_level = static_cast<uint8_t>((s.led_level + 1) % kLedLevelCount);
    return Redraw::Partial;
  case Item::Alert:
    s.alert = !s.alert;
    return Redraw::Partial;
  case Item::TempUnit:
    s.fahrenheit = !s.fahrenheit;
    return Redraw::Partial;
  case Item::Refresh:
    s.refresh_idx = static_cast<uint8_t>((s.refresh_idx + 1) % kRefreshCount);
    return Redraw::Partial;
  case Item::PlotSpan:
    s.span_idx = static_cast<uint8_t>((s.span_idx + 1) % kSpanCount);
    return Redraw::Partial;
  case Item::Theme:
    s.dark = !s.dark;
    return Redraw::Full; // every pixel flips; a partial refresh would ghost
  case Item::Layout:
    s.minimal = !s.minimal;
    return Redraw::Fast; // the legend changes shape
  case Item::Wifi:
    s.offline = !s.offline;
    return Redraw::Partial;
  case Item::Cloud:
    s.cloud = !s.cloud;
    return Redraw::Partial;
  case Item::PadLeds:
    s.pad_led_idx = static_cast<uint8_t>((s.pad_led_idx + 1) % kPadLedCount);
    return Redraw::Partial;
  case Item::Co2Abc:
    s.abc_idx = static_cast<uint8_t>((s.abc_idx + 1) % kAbcCount);
    return Redraw::Partial;
  case Item::PmUnit:
    s.us_aqi = !s.us_aqi;
    return Redraw::Partial;
  default:
    return Redraw::None;
  }
}

} // namespace

int item_count(const State &state) {
  switch (state.group) {
  case Group::Display:
    return kDisplayCount;
  case Group::Network:
    return kNetworkCount;
  case Group::Maintenance:
    return kMaintenanceCount;
  default:
    return kMainCount;
  }
}

Item item_at(const State &state, int index) {
  const int i = wrap(index, 0, item_count(state));
  switch (state.group) {
  case Group::Display:
    return kDisplayItems[i];
  case Group::Network:
    return kNetworkItems[i];
  case Group::Maintenance:
    return kMaintenanceItems[i];
  default:
    return kMainItems[i];
  }
}

const char *group_title(const State &state) {
  switch (state.group) {
  case Group::Display:
    return "Display";
  case Group::Network:
    return "Network";
  case Group::Maintenance:
    return "Maintenance";
  default:
    return "Settings";
  }
}

int wrap(int item, int offset, int count) {
  return ((item + offset) % count + count) % count;
}

bool view_shown(View view, const Settings &s) {
  return view != View::Score || s.led_mode == kLedModeGoIaqs;
}

View wrap_view(View view, int offset, const Settings &s) {
  const int n = kViewCount;
  const int dir = offset < 0 ? -1 : 1;
  int v = static_cast<int>(view);
  for (int left = offset < 0 ? -offset : offset; left > 0; --left) {
    do {
      v = ((v + dir) % n + n) % n;
    } while (!view_shown(static_cast<View>(v), s));
  }
  return static_cast<View>(v);
}

Result handle(State &state, Input input) {
  Result r;
  if (input == Input::Hold) {
    if (state.screen == Screen::Home) {
      // On Home: back to the first view (Summary), refreshing the whole panel
      // to clear ghosting.
      state.view = View::Summary;
      r.redraw = Redraw::Full;
      return r;
    }
    if (state.screen == Screen::TouchTest) {
      state.screen = Screen::Settings;
      r.redraw = Redraw::Fast;
      return r;
    }
    r.close_portal = state.screen == Screen::WifiSetup;
    r.leave_calibration =
        state.screen == Screen::Status && state.status_item == Item::Co2Calibration;
    state.screen = Screen::Home;
    r.redraw = Redraw::Fast;
    return r;
  }
  if (state.screen == Screen::Home) {
    if (input == Input::Middle) {
      state.screen = Screen::Settings;
      state.item = 0;
      state.group = Group::Main;
    } else {
      state.view = wrap_view(state.view, input == Input::Right ? 1 : -1, state.settings);
    }
    r.redraw = Redraw::Fast;
    return r;
  }
  if (state.screen == Screen::Settings && (input == Input::Left || input == Input::Right)) {
    state.item = wrap(state.item, input == Input::Right ? 1 : -1, item_count(state));
    r.redraw = Redraw::Partial;
    return r;
  }
  if (state.screen == Screen::WifiSetup) {
    if (input == Input::Middle) {
      state.screen = Screen::Settings;
      r.close_portal = true;
    } else {
      state.setup_hotspot = !state.setup_hotspot;
      r.switch_portal = !state.settings.offline;
    }
    r.redraw = Redraw::Fast;
    return r;
  }
  if (state.screen == Screen::TouchTest) {
    const int pad = input == Input::Left ? 0 : input == Input::Middle ? 1 : 2;
    ++state.touch_counts[pad];
    r.redraw = Redraw::Partial;
    return r;
  }
  if (state.screen == Screen::Status) {
    if (input == Input::Middle) {
      state.screen = Screen::Settings;
      r.leave_calibration = state.status_item == Item::Co2Calibration;
      r.redraw = Redraw::Fast;
    }
    return r;
  }
  if (state.screen == Screen::Confirm) {
    if (input != Input::Middle) {
      state.confirm_yes = input == Input::Right;
      r.redraw = Redraw::Partial;
      return r;
    }
    state.screen = Screen::Settings;
    r.redraw = Redraw::Fast;
    if (!state.confirm_yes) {
      return r;
    }
    switch (state.confirm_item) {
    case Item::Co2Calibration:
    case Item::FirmwareUpdate:
      state.screen = Screen::Status;
      state.status_item = state.confirm_item;
      r.start_calibration = state.confirm_item == Item::Co2Calibration;
      r.start_update = state.confirm_item == Item::FirmwareUpdate;
      break;
    case Item::FactoryReset:
      r.factory_reset = true;
      break;
    case Item::ResetSettings: {
      Settings defaults;
      defaults.offline = state.settings.offline;
      defaults.cloud = state.settings.cloud;
      state.settings = defaults;
      r.settings_changed = true;
      r.redraw = Redraw::Full;
      if (!view_shown(state.view, state.settings)) {
        state.view = View::Summary;
      }
      break;
    }
    default: {
      const Redraw redraw = change(state.confirm_item, state.settings);
      r.settings_changed = redraw != Redraw::None;
      if (redraw == Redraw::Full) {
        r.redraw = Redraw::Full;
      }
      r.restart = state.confirm_item == Item::Wifi;
      break;
    }
    }
    return r;
  }
  if (state.screen == Screen::SetupChoice) {
    if (input != Input::Middle) {
      state.setup_hotspot = input == Input::Right;
      r.redraw = Redraw::Partial;
      return r;
    }
    state.screen = Screen::WifiSetup;
    r.open_portal = !state.settings.offline;
    r.redraw = Redraw::Fast;
    return r;
  }
  const Item item = item_at(state, state.item);
  if (needs_confirm(item)) {
    state.screen = Screen::Confirm;
    state.confirm_item = item;
    state.confirm_yes = false;
    r.redraw = Redraw::Fast;
    return r;
  }
  if (item == Item::WifiSetup) {
    state.screen = Screen::SetupChoice;
    state.setup_hotspot = false;
    r.redraw = Redraw::Fast;
    return r;
  }
  if (item == Item::Exit) {
    state.screen = Screen::Home;
    r.redraw = Redraw::Fast;
    return r;
  }
  if (item == Item::Display || item == Item::Network || item == Item::Maintenance) {
    state.group = item == Item::Display   ? Group::Display
                  : item == Item::Network ? Group::Network
                                          : Group::Maintenance;
    state.item = 0;
    r.redraw = Redraw::Fast;
    return r;
  }
  if (item == Item::Back) {
    // Back lands on the item that opened the group.
    const Item opener = state.group == Group::Display   ? Item::Display
                        : state.group == Group::Network ? Item::Network
                                                        : Item::Maintenance;
    state.group = Group::Main;
    state.item = 0;
    for (int i = 0; i < kMainCount; ++i) {
      if (kMainItems[i] == opener) {
        state.item = i;
      }
    }
    r.redraw = Redraw::Fast;
    return r;
  }
  if (item == Item::TouchTest) {
    state.screen = Screen::TouchTest;
    state.touch_counts[0] = state.touch_counts[1] = state.touch_counts[2] = 0;
    r.redraw = Redraw::Fast;
    return r;
  }
  r.redraw = change(item, state.settings);
  r.settings_changed = r.redraw != Redraw::None;
  if (!view_shown(state.view, state.settings)) {
    state.view = View::Summary;
  }
  return r;
}

bool needs_confirm(Item item) {
  return item == Item::Wifi || item == Item::Cloud || item == Item::Layout ||
         item == Item::Co2Calibration || item == Item::FirmwareUpdate ||
         item == Item::ResetSettings || item == Item::FactoryReset;
}

const char *confirm_question(Item item, const Settings &s) {
  switch (item) {
  case Item::Wifi:
    return s.offline ? "Go online?" : "Go offline?";
  case Item::Cloud:
    return s.cloud ? "Disable cloud?" : "Enable cloud?";
  case Item::Layout:
    return s.minimal ? "Switch to Full layout?" : "Switch to Simple layout?";
  case Item::Co2Calibration:
    return "Calibrate CO2?";
  case Item::FirmwareUpdate:
    return "Check for update?";
  case Item::ResetSettings:
    return "Reset settings?";
  case Item::FactoryReset:
    return "Factory reset?";
  default:
    return "";
  }
}

const char *confirm_detail(Item item, const Settings &s) {
  switch (item) {
  case Item::Wifi:
    return s.offline ? "WiFi and cloud on. The monitor restarts."
                     : "WiFi and cloud off. The monitor restarts.";
  case Item::Cloud:
    return s.cloud ? "Readings stay on this monitor." : "Readings go to AirGradient.";
  case Item::Layout:
    return s.minimal ? "Names and units on every view." : "Less text, larger figures.";
  case Item::Co2Calibration:
    return "Put it outdoors; it starts after 60 s.";
  case Item::FirmwareUpdate:
    return s.offline ? "Needs WiFi: the monitor is offline." : "Restarts if a new one is found.";
  case Item::ResetSettings:
    return "Restores every setting to its default.";
  case Item::FactoryReset:
    return "Erases WiFi and settings, then restarts.";
  default:
    return "";
  }
}

const char *item_name(Item item) {
  switch (item) {
  case Item::Exit:
    return "Exit";
  case Item::Frontlight:
    return "Frontlight";
  case Item::LedBar:
    return "LED bar";
  case Item::LedLevel:
    return "LED brightness";
  case Item::Alert:
    return "Unhealthy alert";
  case Item::TempUnit:
    return "Temperature";
  case Item::Refresh:
    return "Display refresh";
  case Item::PlotSpan:
    return "Plot span";
  case Item::Theme:
    return "Theme";
  case Item::Layout:
    return "Layout";
  case Item::Display:
    return "Display";
  case Item::Wifi:
    return "Connection";
  case Item::Cloud:
    return "Cloud";
  case Item::WifiSetup:
    return "WiFi setup";
  case Item::PadLeds:
    return "Pad LEDs";
  case Item::Network:
    return "Network";
  case Item::Maintenance:
    return "Maintenance";
  case Item::Back:
    return "Settings";
  case Item::TouchTest:
    return "Touch test";
  case Item::Co2Calibration:
    return "CO2 calibration";
  case Item::FirmwareUpdate:
    return "Firmware update";
  case Item::ResetSettings:
    return "Reset settings";
  case Item::FactoryReset:
    return "Factory reset";
  case Item::Co2Abc:
    return "CO2 ABC";
  case Item::PmUnit:
    return "PM2.5 unit";
  default:
    return "";
  }
}

const char *item_value(Item item, const Settings &s) {
  switch (item) {
  case Item::Exit:
    return "";
  case Item::Frontlight:
    return kFrontlightNames[s.frontlight % kFrontlightLevels];
  case Item::LedBar:
    return kLedModeNames[s.led_mode % kLedModeCount];
  case Item::LedLevel:
    return kLedLevelNames[s.led_level % kLedLevelCount];
  case Item::Alert:
    return s.alert ? "On" : "Off";
  case Item::TempUnit:
    return s.fahrenheit ? "\xc2\xb0"
                          "F"
                        : "\xc2\xb0"
                          "C";
  case Item::Refresh:
    return kRefreshNames[s.refresh_idx % kRefreshCount];
  case Item::PlotSpan:
    return kSpanNames[s.span_idx % kSpanCount];
  case Item::Theme:
    return s.dark ? "Dark" : "Light";
  case Item::Layout:
    return s.minimal ? "Simple" : "Full";
  case Item::Wifi:
    return s.offline ? "Offline" : "Online";
  case Item::Cloud:
    return s.cloud ? "On" : "Off";
  case Item::WifiSetup:
  case Item::TouchTest:
    return "Open";
  case Item::PadLeds:
    return kPadLedNames[s.pad_led_idx % kPadLedCount];
  case Item::Co2Abc:
    return kAbcNames[s.abc_idx % kAbcCount];
  case Item::PmUnit:
    return s.us_aqi ? "US AQI" : "\xc2\xb5g/m\xc2\xb3";
  case Item::Co2Calibration:
    return "Open";
  case Item::FirmwareUpdate:
    return "Check";
  case Item::FactoryReset:
    return "";
  default:
    return "";
  }
}

int co2_step(int ppm) {
  for (int i = 0; i < 8; ++i) {
    if (ppm <= kCo2Limits[i]) {
      return i + 1;
    }
  }
  return kCo2Levels;
}

namespace {

// One GO IAQS band: concentration range and the index range it maps onto.
struct GoBand {
  float c_low;
  float c_high;
  int i_low;
  int i_high;
};

constexpr GoBand kGoPm25[] = {{0, 10, 0, 2}, {11, 25, 3, 6}, {26, 100, 7, 10}};
constexpr GoBand kGoCo2[] = {{450, 800, 0, 2}, {801, 1400, 3, 6}, {1401, 5000, 7, 10}};

int go_sub_score(const GoBand (&bands)[3], float value) {
  float c = std::round(value);
  if (c <= bands[0].c_low) {
    return 10;
  }
  for (const GoBand &b : bands) {
    if (c <= b.c_high) {
      c = c < b.c_low ? b.c_low : c;
      const float index =
          (b.i_high - b.i_low) * (c - b.c_low) / (b.c_high - b.c_low) + b.i_low;
      return 10 - static_cast<int>(std::lround(index));
    }
  }
  return 0;
}

} // namespace

int goiaqs_pm25(float ugm3) { return go_sub_score(kGoPm25, ugm3); }

int goiaqs_co2(int ppm) { return go_sub_score(kGoCo2, static_cast<float>(ppm)); }

int goiaqs_score(const int *subs, int n) {
  int worst = -1;
  int present = 0;
  bool all_equal = true;
  for (int i = 0; i < n; ++i) {
    if (subs[i] < 0) {
      continue;
    }
    if (present > 0 && subs[i] != worst) {
      all_equal = false;
    }
    worst = present == 0 || subs[i] < worst ? subs[i] : worst;
    ++present;
  }
  if (present >= 2 && all_equal && worst <= 7 && worst > 0) {
    return worst - 1;
  }
  return worst;
}

const char *goiaqs_category(int score) {
  return score >= 8 ? "Good" : score >= 4 ? "Moderate" : "Unhealthy";
}

char goiaqs_letter(int score) { return score >= 8 ? 'A' : score >= 4 ? 'B' : 'Z'; }

int goiaqs_summary_slot(int pm_sub, int co2_sub, int previous) {
  if (pm_sub < 0 && co2_sub < 0) {
    return -1;
  }
  if (co2_sub < 0 || (pm_sub >= 0 && co2_sub > pm_sub)) {
    return 0;
  }
  if (pm_sub < 0 || pm_sub > co2_sub) {
    return 1;
  }
  return previous >= 0 ? previous : 1;
}

int pm25_step(float ugm3) {
  for (int i = 0; i < kPm25Levels - 1; ++i) {
    if (ugm3 <= kPm25Limits[i]) {
      return i + 1;
    }
  }
  return kPm25Levels;
}

const char *co2_band_name(int step) {
  return step >= 1 && step <= kCo2Levels ? kCo2Names[step - 1] : "";
}

int co2_face(int step) {
  constexpr int kFaces[kCo2Levels] = {0, 0, 1, 2, 2, 3, 3, 4, 5};
  return step >= 1 && step <= kCo2Levels ? kFaces[step - 1] : -1;
}

int pm25_face(int step) {
  constexpr int kFaces[kPm25Levels] = {0, 0, 1, 1, 2, 2, 3, 3, 4, 5};
  return step >= 1 && step <= kPm25Levels ? kFaces[step - 1] : -1;
}

int alert_grade(int face) {
  constexpr int kUnhealthyFace = 3;
  if (face < 0) {
    return -1;
  }
  return face >= kUnhealthyFace ? face - kUnhealthyFace + 1 : 0;
}

namespace {

// Stores grade in last unless it is -1; true when it rose from 0 to 1 or more.
bool grade_rose(int &last, int grade) {
  if (grade < 0) {
    return false;
  }
  const bool rose = grade >= 1 && last < 1;
  last = grade;
  return rose;
}

} // namespace

int alert_update(AlertState &s, int co2_grade, int pm25_grade) {
  int rose = grade_rose(s.co2, co2_grade) ? kAlertCo2 : 0;
  if (grade_rose(s.pm25, pm25_grade)) {
    rose |= kAlertPm25;
  }
  return rose;
}

namespace {

constexpr Rgb kGreen{0, 255, 0};
constexpr Rgb kYellow{255, 255, 0};
constexpr Rgb kOrange{255, 128, 0};
constexpr Rgb kRed{255, 0, 0};
constexpr Rgb kPurple{128, 0, 128};
constexpr Rgb kBrown{139, 69, 19};
constexpr Rgb kWhite{255, 255, 255};
constexpr Rgb kBlue{0, 0, 255};
constexpr Rgb kServerLostOrange{233, 183, 54};
constexpr Rgb kViolet{139, 24, 248};
// GO IAQS categories on the LED bar, as on gen 9: Good, Moderate, Unhealthy.
constexpr Rgb kIaqsGood{0x64, 0x8E, 0xFF};
constexpr Rgb kIaqsModerate{255, 128, 0};
constexpr Rgb kIaqsUnhealthy{255, 0, 0};

// Colour of each level; 'H' marks the top level, brown.
constexpr char kCo2Colours[] = "GGYOORRPH";
constexpr char kPm25Colours[] = "GGYYOORRPH";

Rgb colour_of(char c) {
  switch (c) {
  case 'G':
    return kGreen;
  case 'Y':
    return kYellow;
  case 'O':
    return kOrange;
  case 'R':
    return kRed;
  case 'H':
    return kBrown;
  default:
    return kPurple;
  }
}

constexpr int kMaxLevelLeds = 9;

} // namespace

void led_bar_frame(const LedInput &in, Rgb out[kLedCount]) {
  for (int i = 0; i < kLedCount; ++i) {
    out[i] = Rgb{};
  }
  if (in.mode == kLedModeOff || in.mode >= kLedModeCount) {
    return;
  }
  switch (in.status) {
  case LedStatus::SetupOpen:
    out[kLedCount / 2] = kBlue;
    return;
  case LedStatus::SetupJoining:
  case LedStatus::ServerConnecting:
    out[((in.tick % kLedCount) + kLedCount) % kLedCount] =
        in.status == LedStatus::SetupJoining ? kWhite : kGreen;
    return;
  case LedStatus::SetupJoined:
  case LedStatus::SetupFailed:
  case LedStatus::ServerOk:
  case LedStatus::ServerFailed:
  case LedStatus::Unregistered: {
    const Rgb all = in.status == LedStatus::SetupJoined    ? kWhite
                    : in.status == LedStatus::SetupFailed  ? kRed
                    : in.status == LedStatus::ServerOk     ? kGreen
                    : in.status == LedStatus::ServerFailed ? kServerLostOrange
                                                           : kViolet;
    for (int i = 0; i < kLedCount; ++i) {
      out[i] = all;
    }
    return;
  }
  default:
    break;
  }

  if (in.mode == kLedModeGoIaqs) {
    // A connection problem clears the bar and shows only LED 0, so it is
    // not read as part of the score.
    const bool problem = in.status == LedStatus::WifiLost || in.status == LedStatus::ServerLost ||
                         in.status == LedStatus::NotRegistered;
    const int subs[2] = {in.pm_ok ? goiaqs_pm25(in.pm25) : -1, in.co2_ok ? goiaqs_co2(in.co2) : -1};
    const int score = goiaqs_score(subs, 2);
    if (!problem && score >= 0) {
      const Rgb c = score >= 8 ? kIaqsGood : score >= 4 ? kIaqsModerate : kIaqsUnhealthy;
      for (int k = 0; k < kLedCount - score; ++k) {
        out[kLedCount - 1 - k] = c;
      }
    }
  } else {
    int step = 0;
    const char *colours = kCo2Colours;
    if (in.mode == kLedModeCo2 && in.co2_ok) {
      step = co2_step(in.co2);
    } else if (in.mode == kLedModePm25 && in.pm_ok) {
      step = pm25_step(in.pm25);
      colours = kPm25Colours;
    }
    if (step > 0) {
      const char c = colours[step - 1];
      const int used = step < kMaxLevelLeds ? step : kMaxLevelLeds;
      for (int k = 0; k < used; ++k) {
        out[kLedCount - 1 - k] = colour_of(c);
      }
    }
  }

  switch (in.status) {
  case LedStatus::WifiLost:
    out[0] = kRed;
    break;
  case LedStatus::ServerLost:
    out[0] = kServerLostOrange;
    break;
  case LedStatus::NotRegistered:
    out[0] = kViolet;
    break;
  default:
    break;
  }
}

LedStatus led_sequence_status(LedSequence &seq, LedNet net, uint32_t now_ms) {
  if (net != seq.last) {
    LedStatus result = LedStatus::None;
    if (seq.last == LedNet::Starting && net == LedNet::NoWifi) {
      result = LedStatus::SetupFailed;
    } else if (seq.last == LedNet::Connecting) {
      result = net == LedNet::Ok              ? LedStatus::ServerOk
               : net == LedNet::ServerLost    ? LedStatus::ServerFailed
               : net == LedNet::NotRegistered ? LedStatus::Unregistered
                                              : LedStatus::None;
    }
    if (result != LedStatus::None) {
      seq.result = result;
      seq.result_until_ms = now_ms + kLedResultMs;
    }
    seq.last = net;
  }
  if (seq.result != LedStatus::None) {
    if (static_cast<int32_t>(seq.result_until_ms - now_ms) > 0) {
      return seq.result;
    }
    seq.result = LedStatus::None;
  }
  switch (net) {
  case LedNet::Starting:
    return LedStatus::SetupJoining;
  case LedNet::Connecting:
    return LedStatus::ServerConnecting;
  case LedNet::NoWifi:
    return LedStatus::WifiLost;
  case LedNet::ServerLost:
    return LedStatus::ServerLost;
  case LedNet::NotRegistered:
    return LedStatus::NotRegistered;
  default:
    return LedStatus::None;
  }
}

const char *pm25_band_name(int step) {
  return step >= 1 && step <= kPm25Levels ? kPm25Names[step - 1] : "";
}

void sensor_status(char *out, size_t len, const Readings &r) {
  const struct {
    bool ok;
    const char *name;
  } sensors[] = {
      {r.co2_present && r.co2_ok, "CO2"}, {r.pm_present && r.pm_ok, "PM2.5"},
      {r.th_present && r.th_ok, "T/RH"},  {r.gas_present, "VOC"},
      {r.hpa_present && r.hpa_ok, "hPa"},
  };
  snprintf(out, len, "All OK");
  bool first = true;
  for (const auto &s : sensors) {
    if (s.ok) {
      continue;
    }
    if (first) {
      snprintf(out, len, "Check %s", s.name);
      first = false;
    } else {
      const size_t used = strlen(out);
      snprintf(out + used, len - used, ", %s", s.name);
    }
  }
}

int clock_tick_step(int span_idx) {
  constexpr int kSteps[kSpanCount] = {15 * 60, 6 * 3600, 86400};
  return kSteps[span_idx >= 0 && span_idx < kSpanCount ? span_idx : 0];
}

int clock_ticks(int64_t now_local, int span_s, int step_s, int64_t *out, int max) {
  const int64_t start = now_local - span_s;
  int64_t t = (start / step_s + 1) * step_s; // first multiple after start
  int n = 0;
  for (; t <= now_local && n < max; t += step_s) {
    out[n++] = t;
  }
  return n;
}

void clock_tick_label(char *out, size_t len, int64_t tick_local, int step_s) {
  constexpr int64_t kDay = 86400;
  if (step_s < kDay) {
    const int64_t s = ((tick_local % kDay) + kDay) % kDay;
    snprintf(out, len, "%02d:%02d", static_cast<int>(s / 3600), static_cast<int>(s / 60 % 60));
    return;
  }
  static constexpr const char *kDays[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  const int64_t day = tick_local >= 0 ? tick_local / kDay : (tick_local - kDay + 1) / kDay;
  snprintf(out, len, "%s", kDays[((day + 4) % 7 + 7) % 7]); // 1970-01-01 was a Thursday
}

int utc_offset_s(int64_t utc, int local_hour, int local_min, int local_sec) {
  constexpr int kDay = 86400;
  const int local = local_hour * 3600 + local_min * 60 + local_sec;
  const int utc_of_day = static_cast<int>(((utc % kDay) + kDay) % kDay);
  int offset = local - utc_of_day;
  if (offset > 14 * 3600) {
    offset -= kDay;
  } else if (offset < -12 * 3600) {
    offset += kDay;
  }
  return offset;
}

void format_temp(char *out, size_t len, float temp) {
  snprintf(out, len, "%.1f", static_cast<double>(temp));
}

} // namespace ui_model
