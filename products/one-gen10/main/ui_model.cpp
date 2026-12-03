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
constexpr const char *kRefreshNames[kRefreshCount] = {"5 s", "15 s", "30 s", "1 min"};
constexpr const char *kSpanNames[kSpanCount] = {"1 h", "24 h", "7 d"};

// Upper limits of each level (inclusive), from the AirGradient LED bar
// documentation; above the last limit is the last level.
constexpr int kCo2Limits[] = {600, 800, 1000, 1250, 1500, 1750, 2000, 3000};
constexpr float kPm25Limits[] = {5, 9, 20, 35.4f, 45, 55.4f, 100, 125.4f, 225.4f};
constexpr int kCo2Levels = sizeof(kCo2Limits) / sizeof(kCo2Limits[0]) + 1;    // 9
constexpr int kPm25Levels = sizeof(kPm25Limits) / sizeof(kPm25Limits[0]) + 1; // 10

// Level names by LED colour: green, yellow / orange, red, purple, and
// alternating purple-red.
constexpr const char *kCo2Names[kCo2Levels] = {"Good",      "Acceptable",     "Moderate",
                                               "Moderate",  "Moderate",       "Unhealthy",
                                               "Unhealthy", "Very unhealthy", "Hazardous"};
constexpr const char *kPm25Names[kPm25Levels] = {
    "Excellent", "Good",      "Moderate",  "Moderate",       "Moderate",
    "Moderate",  "Unhealthy", "Unhealthy", "Very unhealthy", "Hazardous"};

Redraw change(Item item, Settings &s) {
  switch (item) {
  case Item::Frontlight:
    s.frontlight = static_cast<uint8_t>((s.frontlight + 1) % kFrontlightLevels);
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
  default:
    return Redraw::None;
  }
}

} // namespace

int wrap(int item, int offset) {
  const int n = kItemCount;
  return ((item + offset) % n + n) % n;
}

View wrap_view(View view, int offset) {
  const int n = kViewCount;
  return static_cast<View>(((static_cast<int>(view) + offset) % n + n) % n);
}

Result handle(State &state, Input input) {
  Result r;
  if (state.screen == Screen::Home) {
    if (input == Input::Middle) {
      state.screen = Screen::Settings;
      state.item = 0;
    } else {
      state.view = wrap_view(state.view, input == Input::Right ? 1 : -1);
    }
    r.redraw = Redraw::Fast;
    return r;
  }
  if (state.screen == Screen::Settings && (input == Input::Left || input == Input::Right)) {
    state.item = wrap(state.item, input == Input::Right ? 1 : -1);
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
  const Item item = static_cast<Item>(state.item);
  if (item == Item::WifiSetup) {
    state.screen = Screen::WifiSetup;
    state.setup_hotspot = false;
    r.open_portal = !state.settings.offline;
    r.redraw = Redraw::Fast;
    return r;
  }
  if (item == Item::Exit) {
    state.screen = Screen::Home;
    r.redraw = Redraw::Fast;
    return r;
  }
  r.redraw = change(item, state.settings);
  r.settings_changed = r.redraw != Redraw::None;
  r.restart = item == Item::Wifi;
  return r;
}

const char *item_name(Item item) {
  switch (item) {
  case Item::Exit:
    return "Exit";
  case Item::Frontlight:
    return "Frontlight";
  case Item::TempUnit:
    return "Temp unit";
  case Item::Refresh:
    return "Refresh";
  case Item::PlotSpan:
    return "Plot span";
  case Item::Theme:
    return "Theme";
  case Item::Layout:
    return "Layout";
  case Item::Wifi:
    return "WiFi";
  case Item::Cloud:
    return "Cloud";
  case Item::WifiSetup:
    return "WiFi setup";
  default:
    return "";
  }
}

const char *item_value(Item item, const Settings &s) {
  switch (item) {
  case Item::Exit:
    return "Home";
  case Item::Frontlight:
    return kFrontlightNames[s.frontlight % kFrontlightLevels];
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
    return s.minimal ? "Minimal" : "Full";
  case Item::Wifi:
    return s.offline ? "Off" : "On";
  case Item::Cloud:
    return s.cloud ? "On" : "Off";
  case Item::WifiSetup:
    return "Open";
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
  const float tenths = std::round(temp * 10.0f) / 10.0f;
  if (tenths > -10.0f && tenths < 100.0f) {
    snprintf(out, len, "%.1f", static_cast<double>(tenths));
  } else {
    snprintf(out, len, "%ld", std::lround(temp));
  }
}

} // namespace ui_model
