/**
 * AirGradient OneOpenAir — UI model
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ooa_ui_model.h"

#include <cstdio>
#include <cstring>

namespace ui_model {
namespace {

constexpr std::array<const char *, FRONTLIGHT_LEVELS.size()> FRONTLIGHT_NAMES{"Off", "Low", "Med",
                                                                              "High"};
constexpr std::array<const char *, DISPLAY_REFRESH_SECONDS.size()> REFRESH_NAMES{"5 s", "15 s",
                                                                                 "30 s", "60 s"};
constexpr std::array<const char *, PLOT_SPAN_MINUTES.size()> PLOT_SPAN_NAMES{"1 h", "24 h", "7 d"};

constexpr std::array<Item, 3> MAIN_ITEMS{Item::Exit, Item::Display, Item::Maintenance};
constexpr std::array<Item, 6> DISPLAY_ITEMS{Item::Back,   Item::Frontlight, Item::TempUnit,
                                            Item::PmUnit, Item::Refresh,    Item::PlotSpan};
constexpr std::array<Item, 3> MAINTENANCE_ITEMS{Item::Back, Item::TouchTest, Item::ResetSettings};

template <size_t N> int index_of(const std::array<Item, N> &items, Item item) {
  for (size_t i = 0; i < N; ++i) {
    if (items[i] == item) {
      return static_cast<int>(i);
    }
  }
  return 0;
}

View step_view(View view, int offset) {
  const int next = (static_cast<int>(view) + offset + VIEW_COUNT) % VIEW_COUNT;
  return static_cast<View>(next);
}

// Index of value in choices, or -1.
template <size_t N> int choice_index(int value, const std::array<int, N> &choices) {
  for (size_t i = 0; i < N; ++i) {
    if (choices[i] == value) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

// The smallest choice above value; the first choice after the largest. The
// choices are in ascending order.
template <size_t N> int next_choice(int value, const std::array<int, N> &choices) {
  for (const int choice : choices) {
    if (choice > value) {
      return choice;
    }
  }
  return choices[0];
}

// Name of value in names, or fallback when value is not one of the choices.
template <size_t N>
const char *choice_name(int value, const std::array<int, N> &choices,
                        const std::array<const char *, N> &names, const char *fallback) {
  const int index = choice_index(value, choices);
  return index < 0 ? fallback : names[static_cast<size_t>(index)];
}

Result handle_home(State &state, Input input) {
  switch (input) {
  case Input::Left:
    state.view = step_view(state.view, -1);
    return {Redraw::Fast};
  case Input::Right:
    state.view = step_view(state.view, 1);
    return {Redraw::Fast};
  case Input::Middle:
    state.page = Page::Settings;
    state.group = Group::Main;
    state.item = 0;
    return {Redraw::Fast};
  case Input::Hold:
    state.view = View::Summary;
    return {Redraw::Full};
  }
  return {};
}

Result handle_touch_test(State &state, Input input) {
  if (input == Input::Hold) {
    state.page = Page::Settings;
    return {Redraw::Fast};
  }
  const int pad = input == Input::Left ? 0 : input == Input::Middle ? 1 : 2;
  ++state.touch_counts[pad];
  return {Redraw::Partial};
}

Result handle_confirm(State &state, Input input) {
  switch (input) {
  case Input::Left:
  case Input::Right:
    state.confirm_yes = input == Input::Right;
    return {Redraw::Partial};
  case Input::Hold:
    state.page = Page::Home;
    return {Redraw::Fast};
  case Input::Middle:
    break;
  }
  state.page = Page::Settings;
  Result r{Redraw::Fast};
  r.reset_settings = state.confirm_yes && state.confirm_item == Item::ResetSettings;
  return r;
}

Result handle_settings(State &state, Input input) {
  switch (input) {
  case Input::Left:
    state.item = wrap_item(state.group, state.item, -1);
    return {Redraw::Partial};
  case Input::Right:
    state.item = wrap_item(state.group, state.item, 1);
    return {Redraw::Partial};
  case Input::Hold:
    state.page = Page::Home;
    return {Redraw::Fast};
  case Input::Middle:
    break;
  }
  SettingsData &s = state.settings;
  switch (item_at(state.group, state.item)) {
  case Item::Exit:
    state.page = Page::Home;
    return {Redraw::Fast};
  case Item::Display:
  case Item::Maintenance:
    state.group =
        item_at(state.group, state.item) == Item::Display ? Group::Display : Group::Maintenance;
    state.item = 0;
    return {Redraw::Fast};
  case Item::Back:
    // Back lands on the item that opened the group.
    state.item =
        index_of(MAIN_ITEMS, state.group == Group::Display ? Item::Display : Item::Maintenance);
    state.group = Group::Main;
    return {Redraw::Fast};
  case Item::TouchTest:
    state.page = Page::TouchTest;
    for (int &count : state.touch_counts) {
      count = 0;
    }
    return {Redraw::Fast};
  case Item::ResetSettings:
    state.page = Page::Confirm;
    state.confirm_item = Item::ResetSettings;
    state.confirm_yes = false;
    return {Redraw::Fast};
  case Item::Frontlight:
    s.display_brightness = next_choice(s.display_brightness, FRONTLIGHT_LEVELS);
    break;
  case Item::TempUnit:
    s.temperature_unit = s.temperature_unit == TemperatureUnit::Celsius
                             ? TemperatureUnit::Fahrenheit
                             : TemperatureUnit::Celsius;
    break;
  case Item::PmUnit:
    s.pm_standard = s.pm_standard == PmStandard::ugm3 ? PmStandard::UsAqi : PmStandard::ugm3;
    break;
  case Item::Refresh:
    s.display_refresh_interval = next_choice(s.display_refresh_interval, DISPLAY_REFRESH_SECONDS);
    break;
  case Item::PlotSpan:
    s.plot_span = next_choice(s.plot_span, PLOT_SPAN_MINUTES);
    break;
  }
  return {Redraw::Partial, true};
}

} // namespace

Result handle(State &state, Input input) {
  switch (state.page) {
  case Page::Home:
    return handle_home(state, input);
  case Page::Settings:
    return handle_settings(state, input);
  case Page::TouchTest:
    return handle_touch_test(state, input);
  case Page::Confirm:
    return handle_confirm(state, input);
  }
  return {};
}

void sensor_status(char *out, size_t size, const Measures &readings) {
  const struct {
    bool ok;
    const char *name;
  } sensors[] = {
      {readings.co2.is_valid(), "CO2"},
      {readings.pm_a.is_pm_25_valid(), "PM2.5"},
      {readings.temp_hum_a.is_valid(), "T/RH"},
      {readings.tvoc_nox.is_tvoc_raw_valid(), "VOC"},
      {readings.pressure.is_pressure_valid(), "hPa"},
  };
  std::snprintf(out, size, "All OK");
  bool first = true;
  for (const auto &sensor : sensors) {
    if (sensor.ok) {
      continue;
    }
    const size_t used = first ? 0 : std::strlen(out);
    std::snprintf(out + used, size - used, first ? "Check %s" : ", %s", sensor.name);
    first = false;
  }
}

int item_count(Group group) {
  switch (group) {
  case Group::Display:
    return static_cast<int>(DISPLAY_ITEMS.size());
  case Group::Maintenance:
    return static_cast<int>(MAINTENANCE_ITEMS.size());
  case Group::Main:
    break;
  }
  return static_cast<int>(MAIN_ITEMS.size());
}

Item item_at(Group group, int index) {
  const auto i = static_cast<size_t>(wrap_item(group, index, 0));
  switch (group) {
  case Group::Display:
    return DISPLAY_ITEMS[i];
  case Group::Maintenance:
    return MAINTENANCE_ITEMS[i];
  case Group::Main:
    break;
  }
  return MAIN_ITEMS[i];
}

int wrap_item(Group group, int index, int offset) {
  const int count = item_count(group);
  return ((index + offset) % count + count) % count;
}

const char *group_name(Group group) {
  switch (group) {
  case Group::Display:
    return "Display";
  case Group::Maintenance:
    return "Maintenance";
  case Group::Main:
    break;
  }
  return "";
}

const char *confirm_question(Item item) {
  return item == Item::ResetSettings ? "Reset settings?" : "";
}

const char *confirm_detail(Item item) {
  return item == Item::ResetSettings ? "Restores every setting to its default." : "";
}

const char *item_name(Item item) {
  switch (item) {
  case Item::Frontlight:
    return "Frontlight";
  case Item::TempUnit:
    return "Temperature";
  case Item::PmUnit:
    return "PM2.5 unit";
  case Item::Refresh:
    return "Display refresh";
  case Item::PlotSpan:
    return "Plot span";
  case Item::Display:
    return "Display";
  case Item::Maintenance:
    return "Maintenance";
  case Item::Back:
    return "Settings";
  case Item::TouchTest:
    return "Touch test";
  case Item::ResetSettings:
    return "Reset settings";
  case Item::Exit:
    break;
  }
  return "Exit";
}

const char *item_value(Item item, const SettingsData &settings) {
  switch (item) {
  case Item::Frontlight:
    return choice_name(settings.display_brightness, FRONTLIGHT_LEVELS, FRONTLIGHT_NAMES, "Custom");
  case Item::TempUnit:
    return settings.temperature_unit == TemperatureUnit::Fahrenheit ? "\xc2\xb0"
                                                                      "F"
                                                                    : "\xc2\xb0"
                                                                      "C";
  case Item::PmUnit:
    return settings.pm_standard == PmStandard::UsAqi ? "US AQI" : "\xc2\xb5g/m\xc2\xb3";
  case Item::Refresh:
    return choice_name(settings.display_refresh_interval, DISPLAY_REFRESH_SECONDS, REFRESH_NAMES,
                       "");
  case Item::PlotSpan:
    return choice_name(settings.plot_span, PLOT_SPAN_MINUTES, PLOT_SPAN_NAMES, "");
  case Item::TouchTest:
    return "Open";
  case Item::Exit:
  case Item::Display:
  case Item::Maintenance:
  case Item::Back:
  case Item::ResetSettings:
    break;
  }
  return "";
}

int plot_span_index(int minutes) {
  const int index = choice_index(minutes, PLOT_SPAN_MINUTES);
  return index < 0 ? 0 : index;
}

const char *level_name(air_quality::Co2Category category) {
  using air_quality::Co2Category;
  switch (category) {
  case Co2Category::Excellent:
    return "Excellent";
  case Co2Category::Acceptable:
    return "Acceptable";
  case Co2Category::NotIdeal:
    return "Not ideal";
  case Co2Category::ToBeAvoided:
    return "To be avoided";
  case Co2Category::Unhealthy:
    return "Unhealthy";
  case Co2Category::VeryUnhealthy:
    return "Very unhealthy";
  case Co2Category::Invalid:
    break;
  }
  return "";
}

const char *level_name(air_quality::UsAqiCategory category) {
  using air_quality::UsAqiCategory;
  switch (category) {
  case UsAqiCategory::Good:
    return "Good";
  case UsAqiCategory::Moderate:
    return "Moderate";
  case UsAqiCategory::UnhealthySensitive:
    return "Unhealthy (sensitive)";
  case UsAqiCategory::Unhealthy:
    return "Unhealthy";
  case UsAqiCategory::VeryUnhealthy:
    return "Very unhealthy";
  case UsAqiCategory::Hazardous:
    return "Hazardous";
  case UsAqiCategory::Invalid:
    break;
  }
  return "";
}

} // namespace ui_model
