/**
 * AirGradient OneOpenAir — UI model tests
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include <catch2/catch_test_macros.hpp>

#include <string>

#include <string>

#include "ui/ooa_ui_model.h"

using ui_model::Input;
using ui_model::Page;
using ui_model::Redraw;
using ui_model::View;

TEST_CASE("Home: left and right step through the views and wrap around", "[oneopenair][ui_model]") {
  ui_model::State state;
  REQUIRE(state.view == View::Summary);

  const View order[] = {View::Co2,       View::Pm25,    View::Co2Trend, View::Pm25Trend,
                        View::TempTrend, View::RhTrend, View::System,   View::Summary};
  for (const View view : order) {
    CHECK(ui_model::handle(state, Input::Right).redraw == Redraw::Fast);
    CHECK(state.view == view);
  }

  CHECK(ui_model::handle(state, Input::Left).redraw == Redraw::Fast);
  CHECK(state.view == View::System);
  ui_model::handle(state, Input::Right);
  CHECK(state.view == View::Summary);
}

TEST_CASE("Home: hold goes back to Summary with a full refresh", "[oneopenair][ui_model]") {
  ui_model::State state;
  ui_model::handle(state, Input::Right);
  CHECK(ui_model::handle(state, Input::Hold).redraw == Redraw::Full);
  CHECK(state.view == View::Summary);
}

TEST_CASE("Settings: middle opens the carousel at Exit and closes it there",
          "[oneopenair][ui_model]") {
  ui_model::State state;
  ui_model::handle(state, Input::Right);
  CHECK(ui_model::handle(state, Input::Middle).redraw == Redraw::Fast);
  CHECK(state.page == Page::Settings);
  CHECK(state.item == 0);

  // Left and right scroll and wrap around without changing a value.
  CHECK(ui_model::handle(state, Input::Left).redraw == Redraw::Partial);
  CHECK(state.item == ui_model::item_count(ui_model::Group::Main) - 1);
  ui_model::handle(state, Input::Right);
  CHECK(state.item == 0);

  const ui_model::Result exit = ui_model::handle(state, Input::Middle);
  CHECK(exit.redraw == Redraw::Fast);
  CHECK_FALSE(exit.settings_changed);
  CHECK(state.page == Page::Home);
  CHECK(state.view == View::Co2); // the Home view is kept

  ui_model::handle(state, Input::Middle);
  CHECK(ui_model::handle(state, Input::Hold).redraw == Redraw::Fast);
  CHECK(state.page == Page::Home);
}

TEST_CASE("Settings: groups open at Back and Back returns to the group's item",
          "[oneopenair][ui_model]") {
  using ui_model::Group;
  using ui_model::Item;
  ui_model::State state;
  ui_model::handle(state, Input::Middle);
  CHECK(std::string(ui_model::group_name(state.group)).empty());
  ui_model::handle(state, Input::Right);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::Display);

  const ui_model::Result open = ui_model::handle(state, Input::Middle);
  CHECK(open.redraw == Redraw::Fast);
  CHECK_FALSE(open.settings_changed);
  CHECK(state.group == Group::Display);
  CHECK(ui_model::item_at(state.group, state.item) == Item::Back);
  CHECK(std::string(ui_model::group_name(state.group)) == "Display");
  CHECK(ui_model::item_count(Group::Display) == 6);

  ui_model::handle(state, Input::Middle);
  CHECK(state.group == Group::Main);
  CHECK(ui_model::item_at(state.group, state.item) == Item::Display);

  // Settings opens again at the main items after a hold from a group.
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Hold);
  ui_model::handle(state, Input::Middle);
  CHECK(state.group == Group::Main);
  CHECK(state.item == 0);
}

TEST_CASE("Maintenance: Touch test counts touches and Hold returns to the group",
          "[oneopenair][ui_model]") {
  using ui_model::Group;
  using ui_model::Item;
  ui_model::State state;
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Left);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::Maintenance);
  ui_model::handle(state, Input::Middle);
  CHECK(state.group == Group::Maintenance);
  CHECK(std::string(ui_model::group_name(state.group)) == "Maintenance");
  ui_model::handle(state, Input::Right);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::TouchTest);
  CHECK(std::string(ui_model::item_value(Item::TouchTest, state.settings)) == "Open");

  CHECK(ui_model::handle(state, Input::Middle).redraw == Redraw::Fast);
  CHECK(state.page == Page::TouchTest);
  CHECK(ui_model::handle(state, Input::Left).redraw == Redraw::Partial);
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Right);
  CHECK(state.touch_counts[0] == 1);
  CHECK(state.touch_counts[1] == 2);
  CHECK(state.touch_counts[2] == 1);

  CHECK(ui_model::handle(state, Input::Hold).redraw == Redraw::Fast);
  CHECK(state.page == Page::Settings);
  CHECK(ui_model::item_at(state.group, state.item) == Item::TouchTest);

  // Opening it again starts from zero.
  ui_model::handle(state, Input::Middle);
  CHECK(state.touch_counts[1] == 0);
  ui_model::handle(state, Input::Hold);

  // Back returns to the main items at Maintenance.
  ui_model::handle(state, Input::Left);
  ui_model::handle(state, Input::Middle);
  CHECK(state.group == Group::Main);
  CHECK(ui_model::item_at(state.group, state.item) == Item::Maintenance);
}

TEST_CASE("Maintenance: Reset settings asks first and resets only on Yes",
          "[oneopenair][ui_model]") {
  using ui_model::Item;
  ui_model::State state;
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Left);
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Left);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::ResetSettings);

  ui_model::handle(state, Input::Middle);
  CHECK(state.page == Page::Confirm);
  CHECK_FALSE(state.confirm_yes); // No is chosen first
  ui_model::Result r = ui_model::handle(state, Input::Middle);
  CHECK(state.page == Page::Settings);
  CHECK_FALSE(r.reset_settings);

  ui_model::handle(state, Input::Middle);
  CHECK(ui_model::handle(state, Input::Right).redraw == Redraw::Partial);
  CHECK(state.confirm_yes);
  ui_model::handle(state, Input::Left);
  CHECK_FALSE(state.confirm_yes);
  ui_model::handle(state, Input::Right);
  r = ui_model::handle(state, Input::Middle);
  CHECK(r.reset_settings);
  CHECK_FALSE(r.settings_changed);
  CHECK(r.redraw == Redraw::Fast);
  CHECK(state.page == Page::Settings);

  // Hold leaves the Confirm page for Home without resetting.
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Right);
  r = ui_model::handle(state, Input::Hold);
  CHECK_FALSE(r.reset_settings);
  CHECK(state.page == Page::Home);
}

TEST_CASE("Settings: middle steps the centre item to its next value", "[oneopenair][ui_model]") {
  using ui_model::Item;
  ui_model::State state;
  ui_model::handle(state, Input::Middle);
  auto select = [&](Item item) {
    while (ui_model::item_at(state.group, state.item) != item) {
      ui_model::handle(state, Input::Right);
    }
  };
  select(Item::Display);
  ui_model::handle(state, Input::Middle);

  select(Item::Frontlight);
  CHECK(std::string(ui_model::item_value(Item::Frontlight, state.settings)) == "High");
  const ui_model::Result r = ui_model::handle(state, Input::Middle);
  CHECK(r.redraw == Redraw::Partial);
  CHECK(r.settings_changed);
  CHECK(std::string(ui_model::item_value(Item::Frontlight, state.settings)) == "Off");
  ui_model::handle(state, Input::Middle);
  CHECK(std::string(ui_model::item_value(Item::Frontlight, state.settings)) == "Low");

  select(Item::TempUnit);
  ui_model::handle(state, Input::Middle);
  CHECK(state.settings.temperature_unit == TemperatureUnit::Fahrenheit);
  CHECK(std::string(ui_model::item_value(Item::TempUnit, state.settings)) == "\xc2\xb0"
                                                                             "F");

  select(Item::PmUnit);
  CHECK(std::string(ui_model::item_value(Item::PmUnit, state.settings)) == "\xc2\xb5g/m\xc2\xb3");
  ui_model::handle(state, Input::Middle);
  CHECK(state.settings.pm_standard == PmStandard::UsAqi);
  CHECK(std::string(ui_model::item_value(Item::PmUnit, state.settings)) == "US AQI");

  select(Item::Refresh);
  CHECK(std::string(ui_model::item_value(Item::Refresh, state.settings)) == "5 s");
  for (size_t i = 0; i < DISPLAY_REFRESH_SECONDS.size(); ++i) {
    ui_model::handle(state, Input::Middle);
  }
  CHECK(std::string(ui_model::item_value(Item::Refresh, state.settings)) == "5 s");

  select(Item::PlotSpan);
  ui_model::handle(state, Input::Middle);
  CHECK(std::string(ui_model::item_value(Item::PlotSpan, state.settings)) == "24 h");
  CHECK(std::string(ui_model::item_value(Item::Exit, state.settings)).empty());
}

TEST_CASE("Sensor status names the sensors without a valid reading", "[oneopenair][ui_model]") {
  Measures readings;
  readings.co2.co2 = 600;
  readings.pm_a.pm_25 = 5.0f;
  readings.temp_hum_a.temperature = 22.0f;
  readings.temp_hum_a.humidity = 40.0f;
  readings.tvoc_nox.tvoc_raw = 30000;
  readings.pressure.pressure = 1013.0f;
  char status[48];
  ui_model::sensor_status(status, sizeof(status), readings);
  CHECK(std::string(status) == "All OK");

  readings.pm_a.pm_25 = MeasuresInvalid::PM;
  ui_model::sensor_status(status, sizeof(status), readings);
  CHECK(std::string(status) == "Check PM2.5");

  readings.pressure.pressure = MeasuresInvalid::PRESSURE;
  ui_model::sensor_status(status, sizeof(status), readings);
  CHECK(std::string(status) == "Check PM2.5, hPa");
}

TEST_CASE("Air quality categories have display names", "[oneopenair][ui_model]") {
  using air_quality::Co2Category;
  using air_quality::UsAqiCategory;
  CHECK(std::string(ui_model::level_name(Co2Category::Excellent)) == "Excellent");
  CHECK(std::string(ui_model::level_name(Co2Category::NotIdeal)) == "Not ideal");
  CHECK(std::string(ui_model::level_name(Co2Category::VeryUnhealthy)) == "Very unhealthy");
  CHECK(std::string(ui_model::level_name(Co2Category::Invalid)).empty());
  CHECK(std::string(ui_model::level_name(UsAqiCategory::Good)) == "Good");
  CHECK(std::string(ui_model::level_name(UsAqiCategory::UnhealthySensitive)) ==
        "Unhealthy (sensitive)");
  CHECK(std::string(ui_model::level_name(UsAqiCategory::Hazardous)) == "Hazardous");
  CHECK(std::string(ui_model::level_name(UsAqiCategory::Invalid)).empty());
}
