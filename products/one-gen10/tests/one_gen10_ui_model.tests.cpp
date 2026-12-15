/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <string>

#include "trend.h"
#include "ui_model.h"

using namespace ui_model;

namespace {

// Settings with `item` in the centre, in the carousel that holds it (the main
// one for Back).
State in_settings(Item item) {
  State s;
  s.screen = Screen::Settings;
  for (Group group : {Group::Display, Group::Network, Group::Maintenance, Group::Main}) {
    s.group = group;
    for (int i = 0; i < item_count(s); ++i) {
      if (item_at(s, i) == item) {
        s.item = i;
        return s;
      }
    }
  }
  return s;
}

} // namespace

TEST_CASE("Home: left and right step through the views and wrap around") {
  State s;
  s.settings.led_mode = kLedModeGoIaqs;
  REQUIRE(handle(s, Input::Right).redraw == Redraw::Fast);
  REQUIRE(s.view == View::Score);
  handle(s, Input::Right);
  REQUIRE(s.view == View::Co2);
  handle(s, Input::Right);
  REQUIRE(s.view == View::Pm25);
  handle(s, Input::Right);
  REQUIRE(s.view == View::Co2Trend);
  handle(s, Input::Right);
  REQUIRE(s.view == View::Pm25Trend);
  handle(s, Input::Right);
  REQUIRE(s.view == View::TempTrend);
  handle(s, Input::Right);
  REQUIRE(s.view == View::RhTrend);
  handle(s, Input::Right);
  REQUIRE(s.view == View::System);
  handle(s, Input::Right);
  REQUIRE(s.view == View::Summary);
  handle(s, Input::Left);
  REQUIRE(s.view == View::System);
  REQUIRE(s.screen == Screen::Home);
}

TEST_CASE("Home: Score is only there while the LED bar shows GO IAQS") {
  State s; // LED bar on CO2
  handle(s, Input::Right);
  REQUIRE(s.view == View::Co2);
  handle(s, Input::Left);
  REQUIRE(s.view == View::Summary);
  REQUIRE_FALSE(view_shown(View::Score, s.settings));
  s.settings.led_mode = kLedModeGoIaqs;
  REQUIRE(view_shown(View::Score, s.settings));

  // Switching the LED bar away from GO IAQS while Score is current goes back to Summary.
  s = in_settings(Item::LedBar);
  s.view = View::Score;
  s.settings.led_mode = kLedModeGoIaqs;
  handle(s, Input::Middle);
  REQUIRE(s.settings.led_mode == kLedModeOff);
  REQUIRE(s.view == View::Summary);
}

TEST_CASE("Home: middle opens Settings at Exit; Exit returns to the same view") {
  State s;
  s.view = View::Pm25;
  s.item = 3;
  const Result r = handle(s, Input::Middle);
  REQUIRE(r.redraw == Redraw::Fast);
  REQUIRE(s.screen == Screen::Settings);
  REQUIRE(item_at(s, s.item) == Item::Exit);

  handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::Home);
  REQUIRE(s.view == View::Pm25);
}

TEST_CASE("Settings carousel wraps around in both directions") {
  State s = in_settings(Item::Exit);
  REQUIRE(handle(s, Input::Left).redraw == Redraw::Partial);
  REQUIRE(s.item == kMainCount - 1);
  REQUIRE(handle(s, Input::Right).redraw == Redraw::Partial);
  REQUIRE(s.item == 0);
  for (int i = 0; i < kMainCount; ++i) {
    handle(s, Input::Right);
  }
  REQUIRE(s.item == 0);
  REQUIRE(wrap(0, -1, kMainCount) == kMainCount - 1);
  REQUIRE(wrap(kMainCount - 1, 1, kMainCount) == 0);
}

TEST_CASE("Display, Network and Maintenance open their own carousels; Back returns") {
  State l = in_settings(Item::Display);
  REQUIRE(l.group == Group::Main);
  handle(l, Input::Middle);
  REQUIRE(l.group == Group::Display);
  REQUIRE(std::strcmp(group_title(l), "Display") == 0);
  REQUIRE(item_count(l) == kDisplayCount);
  REQUIRE(item_at(l, 1) == Item::Theme);
  REQUIRE(std::strlen(item_value(Item::Display, l.settings)) == 0); // name only
  handle(l, Input::Middle); // Back
  REQUIRE(l.group == Group::Main);
  REQUIRE(item_at(l, l.item) == Item::Display);

  State s = in_settings(Item::Network);
  REQUIRE(s.group == Group::Main);
  REQUIRE(handle(s, Input::Middle).redraw == Redraw::Fast);
  REQUIRE(s.group == Group::Network);
  REQUIRE(std::strcmp(group_title(s), "Network") == 0);
  REQUIRE(s.item == 0);
  REQUIRE(item_at(s, s.item) == Item::Back);
  REQUIRE(std::strcmp(item_name(Item::Back), "Settings") == 0); // drawn after a left chevron
  REQUIRE(std::strlen(item_value(Item::Back, s.settings)) == 0);
  handle(s, Input::Left);
  REQUIRE(s.item == kNetworkCount - 1);
  REQUIRE(item_at(s, s.item) == Item::Cloud);
  handle(s, Input::Right);
  handle(s, Input::Middle); // Back
  REQUIRE(s.group == Group::Main);
  REQUIRE(item_at(s, s.item) == Item::Network);

  s = in_settings(Item::Maintenance);
  handle(s, Input::Middle);
  REQUIRE(s.group == Group::Maintenance);
  REQUIRE(std::strcmp(group_title(s), "Maintenance") == 0);
  handle(s, Input::Middle); // Back
  REQUIRE(item_at(s, s.item) == Item::Maintenance);

  // A page opened from a group returns to it.
  s = in_settings(Item::Cloud);
  REQUIRE(s.group == Group::Network);
  handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::Confirm);
  handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::Settings);
  REQUIRE(s.group == Group::Network);

  // Home opens the main carousel again.
  s = in_settings(Item::TouchTest);
  REQUIRE(s.group == Group::Maintenance);
  handle(s, Input::Hold);
  handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::Settings);
  REQUIRE(s.group == Group::Main);
  REQUIRE(s.item == 0);
}

TEST_CASE("Middle on Exit returns Home without changing settings") {
  State s = in_settings(Item::Exit);
  const Result r = handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::Home);
  REQUIRE(r.redraw == Redraw::Fast);
  REQUIRE_FALSE(r.settings_changed);
}

TEST_CASE("Middle cycles the centre value and reports a change") {
  State s = in_settings(Item::Frontlight);
  for (uint8_t expected : {0, 1, 2, 3}) {
    const Result r = handle(s, Input::Middle);
    REQUIRE(r.settings_changed);
    REQUIRE(r.redraw == Redraw::Partial);
    REQUIRE(s.settings.frontlight == expected);
  }

  s = in_settings(Item::TempUnit);
  handle(s, Input::Middle);
  REQUIRE(s.settings.fahrenheit);
  REQUIRE(std::strcmp(item_value(Item::TempUnit, s.settings), "\xc2\xb0"
                                                              "F") == 0);

  s = in_settings(Item::Refresh);
  const uint8_t before = s.settings.refresh_idx;
  handle(s, Input::Middle);
  REQUIRE(s.settings.refresh_idx == (before + 1) % kRefreshCount);
}

TEST_CASE("Changing the theme asks for a full refresh") {
  State s = in_settings(Item::Theme);
  REQUIRE(std::strcmp(item_value(Item::Theme, s.settings), "Light") == 0);
  const Result r = handle(s, Input::Middle);
  REQUIRE(s.settings.dark);
  REQUIRE(r.redraw == Redraw::Full);
  REQUIRE(std::strcmp(item_value(Item::Theme, s.settings), "Dark") == 0);
}

TEST_CASE("Layout toggles Full and Simple after a Confirm page") {
  State s = in_settings(Item::Layout);
  REQUIRE(std::strcmp(item_name(Item::Layout), "Layout") == 0);
  REQUIRE(std::strcmp(item_value(Item::Layout, s.settings), "Full") == 0);
  handle(s, Input::Middle); // Confirm page
  REQUIRE(std::strcmp(confirm_question(Item::Layout, s.settings), "Switch to Simple layout?") == 0);
  handle(s, Input::Right);
  const Result r = handle(s, Input::Middle);
  REQUIRE(r.settings_changed);
  REQUIRE(r.redraw == Redraw::Fast);
  REQUIRE(s.settings.minimal);
  REQUIRE(std::strcmp(item_value(Item::Layout, s.settings), "Simple") == 0);
}

TEST_CASE("Levels follow the LED bar ranges, upper limits inclusive") {
  REQUIRE(co2_step(600) == 1);
  REQUIRE(co2_step(601) == 2);
  REQUIRE(co2_step(1180) == 4);
  REQUIRE(co2_step(1500) == 5);
  REQUIRE(co2_step(3000) == 8);
  REQUIRE(co2_step(3001) == 9);
  REQUIRE(pm25_step(5.0f) == 1);
  REQUIRE(pm25_step(7.0f) == 2);
  REQUIRE(pm25_step(35.4f) == 4);
  REQUIRE(pm25_step(35.5f) == 5);
  REQUIRE(pm25_step(55.4f) == 6);
  REQUIRE(pm25_step(125.4f) == 8);
  REQUIRE(pm25_step(126.0f) == 9);
  REQUIRE(pm25_step(225.4f) == 9);
  REQUIRE(pm25_step(226.0f) == 10);
}

TEST_CASE("Level names are the CO2 and US AQI categories") {
  REQUIRE(std::strcmp(co2_band_name(co2_step(500)), "Excellent") == 0);
  REQUIRE(std::strcmp(co2_band_name(co2_step(800)), "Excellent") == 0);
  REQUIRE(std::strcmp(co2_band_name(co2_step(950)), "Acceptable") == 0);
  REQUIRE(std::strcmp(co2_band_name(co2_step(1180)), "Not ideal") == 0);
  REQUIRE(std::strcmp(co2_band_name(co2_step(1600)), "To be avoided") == 0);
  REQUIRE(std::strcmp(co2_band_name(co2_step(2500)), "Unhealthy") == 0);
  REQUIRE(std::strcmp(co2_band_name(co2_step(3500)), "Very unhealthy") == 0);
  REQUIRE(std::strcmp(pm25_band_name(pm25_step(3.0f)), "Good") == 0);
  REQUIRE(std::strcmp(pm25_band_name(pm25_step(9.0f)), "Good") == 0);
  REQUIRE(std::strcmp(pm25_band_name(pm25_step(20.0f)), "Moderate") == 0);
  REQUIRE(std::strcmp(pm25_band_name(pm25_step(41.0f)), "Unhealthy (sensitive)") == 0);
  REQUIRE(std::strcmp(pm25_band_name(pm25_step(80.0f)), "Unhealthy") == 0);
  REQUIRE(std::strcmp(pm25_band_name(pm25_step(150.0f)), "Very unhealthy") == 0);
  REQUIRE(std::strcmp(pm25_band_name(pm25_step(300.0f)), "Hazardous") == 0);
  REQUIRE(std::strcmp(co2_band_name(0), "") == 0);
}

TEST_CASE("Alert grade starts at Unhealthy") {
  REQUIRE(alert_grade(co2_face(co2_step(1500))) == 0);
  REQUIRE(alert_grade(co2_face(co2_step(1501))) == 1);
  REQUIRE(alert_grade(co2_face(co2_step(2500))) == 2);
  REQUIRE(alert_grade(co2_face(co2_step(3500))) == 3);
  REQUIRE(alert_grade(pm25_face(pm25_step(55.4f))) == 0);
  REQUIRE(alert_grade(pm25_face(pm25_step(56.0f))) == 1);
  REQUIRE(alert_grade(pm25_face(pm25_step(300.0f))) == 3);
  REQUIRE(alert_grade(-1) == -1);
}

TEST_CASE("Alert fires when a metric enters Unhealthy or worse") {
  AlertState s;
  REQUIRE(alert_update(s, 0, 0) == 0);
  REQUIRE(alert_update(s, 1, 0) == kAlertCo2); // CO2 becomes Unhealthy
  REQUIRE(alert_update(s, 1, 0) == 0);         // stays
  REQUIRE(alert_update(s, 2, 0) == 0);         // Very unhealthy: no new alert
  REQUIRE(alert_update(s, 3, 0) == 0);         // Hazardous: no new alert
  REQUIRE(alert_update(s, 1, 0) == 0);         // falls back
  REQUIRE(alert_update(s, 1, 1) == kAlertPm25); // PM2.5 becomes Unhealthy
  REQUIRE(alert_update(s, -1, -1) == 0);        // no readings keep the grades
  REQUIRE(alert_update(s, 1, 1) == 0);
  REQUIRE(alert_update(s, 0, 0) == 0);
  REQUIRE(alert_update(s, 2, 2) == (kAlertCo2 | kAlertPm25));
}

namespace {

// One letter per LED, index 0 first: G Y O R P (purple) N (brown) W B V (violet)
// S (server-lost orange) A (GO IAQS Good blue), '.' for off.
std::string led_string(const LedInput &in) {
  Rgb out[kLedCount];
  led_bar_frame(in, out);
  std::string str;
  for (const Rgb &c : out) {
    if (c == Rgb{}) {
      str += '.';
    } else if (c == Rgb{0, 255, 0}) {
      str += 'G';
    } else if (c == Rgb{255, 255, 0}) {
      str += 'Y';
    } else if (c == Rgb{255, 128, 0}) {
      str += 'O';
    } else if (c == Rgb{255, 0, 0}) {
      str += 'R';
    } else if (c == Rgb{128, 0, 128}) {
      str += 'P';
    } else if (c == Rgb{139, 69, 19}) {
      str += 'N';
    } else if (c == Rgb{255, 255, 255}) {
      str += 'W';
    } else if (c == Rgb{0, 0, 255}) {
      str += 'B';
    } else if (c == Rgb{139, 24, 248}) {
      str += 'V';
    } else if (c == Rgb{233, 183, 54}) {
      str += 'S';
    } else if (c == Rgb{0x64, 0x8E, 0xFF}) {
      str += 'A';
    } else {
      str += '?';
    }
  }
  return str;
}

LedInput co2_input(int ppm) {
  LedInput in;
  in.mode = kLedModeCo2;
  in.co2_ok = true;
  in.co2 = ppm;
  return in;
}

} // namespace

TEST_CASE("LED bar fills one LED per CO2 level from the last index") {
  REQUIRE(led_string(co2_input(500)) == "..........G");
  REQUIRE(led_string(co2_input(700)) == ".........GG");
  REQUIRE(led_string(co2_input(900)) == "........YYY");
  REQUIRE(led_string(co2_input(1100)) == ".......OOOO");
  REQUIRE(led_string(co2_input(1400)) == "......OOOOO");
  REQUIRE(led_string(co2_input(1600)) == ".....RRRRRR");
  REQUIRE(led_string(co2_input(1900)) == "....RRRRRRR");
  REQUIRE(led_string(co2_input(2500)) == "...PPPPPPPP");
  REQUIRE(led_string(co2_input(3500)) == "..NNNNNNNNN");
}

TEST_CASE("LED bar shows PM2.5 levels, nine LEDs at most") {
  LedInput in;
  in.mode = kLedModePm25;
  in.pm_ok = true;
  in.pm25 = 3.0f;
  REQUIRE(led_string(in) == "..........G");
  in.pm25 = 30.0f;
  REQUIRE(led_string(in) == ".......YYYY");
  in.pm25 = 50.0f;
  REQUIRE(led_string(in) == ".....OOOOOO");
  in.pm25 = 150.0f;
  REQUIRE(led_string(in) == "..PPPPPPPPP");
  in.pm25 = 300.0f;
  REQUIRE(led_string(in) == "..NNNNNNNNN");
}

TEST_CASE("LED bar shows the GO IAQS score, 11 - score LEDs") {
  LedInput in;
  in.mode = kLedModeGoIaqs;
  REQUIRE(led_string(in) == "...........");
  in.co2_ok = true;
  in.co2 = 420;
  REQUIRE(led_string(in) == "..........A");
  in.pm_ok = true;
  in.pm25 = 12.0f; // PM 7, CO2 10: score 7
  REQUIRE(led_string(in) == "......OOOOO");
  in.pm25 = 6.0f; // PM 9, CO2 10: score 9
  REQUIRE(led_string(in) == ".........AA");
  in.pm25 = 80.0f; // PM 1: score 1
  REQUIRE(led_string(in) == ".RRRRRRRRRR");
  in.pm25 = 250.0f; // score 0: all 11
  REQUIRE(led_string(in) == "RRRRRRRRRRR");
  in.status = LedStatus::WifiLost;
  REQUIRE(led_string(in) == "R..........");
  in.status = LedStatus::ServerLost;
  REQUIRE(led_string(in) == "S..........");
}

TEST_CASE("LED bar: off, no reading, connection problems and WiFi setup") {
  LedInput in = co2_input(500);
  in.mode = kLedModeOff;
  in.status = LedStatus::WifiLost;
  REQUIRE(led_string(in) == "...........");

  in = co2_input(500);
  in.co2_ok = false;
  REQUIRE(led_string(in) == "...........");

  in = co2_input(500);
  in.status = LedStatus::WifiLost;
  REQUIRE(led_string(in) == "R.........G");
  in.status = LedStatus::ServerLost;
  REQUIRE(led_string(in) == "S.........G");
  in.status = LedStatus::NotRegistered;
  REQUIRE(led_string(in) == "V.........G");

  in.status = LedStatus::SetupOpen;
  REQUIRE(led_string(in) == ".....B.....");
  in.status = LedStatus::SetupJoining;
  in.tick = 2;
  REQUIRE(led_string(in) == "..W........");
  in.tick = 13;
  REQUIRE(led_string(in) == "..W........");
  in.status = LedStatus::SetupJoined;
  REQUIRE(led_string(in) == "WWWWWWWWWWW");
  in.status = LedStatus::SetupFailed;
  REQUIRE(led_string(in) == "RRRRRRRRRRR");
}

TEST_CASE("LED bar connection sequence follows gen 9") {
  LedSequence seq;
  REQUIRE(led_sequence_status(seq, LedNet::Starting, 0) == LedStatus::SetupJoining);
  REQUIRE(led_sequence_status(seq, LedNet::Connecting, 100) == LedStatus::ServerConnecting);
  REQUIRE(led_sequence_status(seq, LedNet::Ok, 200) == LedStatus::ServerOk);
  REQUIRE(led_sequence_status(seq, LedNet::Ok, 200 + kLedResultMs - 1) == LedStatus::ServerOk);
  REQUIRE(led_sequence_status(seq, LedNet::Ok, 200 + kLedResultMs) == LedStatus::None);

  seq = LedSequence{};
  REQUIRE(led_sequence_status(seq, LedNet::NoWifi, 0) == LedStatus::SetupFailed);
  REQUIRE(led_sequence_status(seq, LedNet::NoWifi, kLedResultMs) == LedStatus::WifiLost);

  seq = LedSequence{};
  led_sequence_status(seq, LedNet::Connecting, 0);
  REQUIRE(led_sequence_status(seq, LedNet::ServerLost, 10) == LedStatus::ServerFailed);
  REQUIRE(led_sequence_status(seq, LedNet::ServerLost, 10 + kLedResultMs) ==
          LedStatus::ServerLost);

  seq = LedSequence{};
  led_sequence_status(seq, LedNet::Connecting, 0);
  REQUIRE(led_sequence_status(seq, LedNet::NotRegistered, 10) == LedStatus::Unregistered);
  REQUIRE(led_sequence_status(seq, LedNet::NotRegistered, 10 + kLedResultMs) ==
          LedStatus::NotRegistered);

  // Losing the server later only lights LED 0.
  REQUIRE(led_sequence_status(seq, LedNet::Ok, 20000) == LedStatus::None);
  REQUIRE(led_sequence_status(seq, LedNet::ServerLost, 30000) == LedStatus::ServerLost);
}

TEST_CASE("LED bar running LEDs and result colours") {
  LedInput in;
  in.status = LedStatus::ServerConnecting;
  in.tick = 3;
  REQUIRE(led_string(in) == "...G.......");
  in.status = LedStatus::ServerOk;
  REQUIRE(led_string(in) == "GGGGGGGGGGG");
  in.status = LedStatus::ServerFailed;
  REQUIRE(led_string(in) == "SSSSSSSSSSS");
  in.status = LedStatus::Unregistered;
  REQUIRE(led_string(in) == "VVVVVVVVVVV");
}

TEST_CASE("LED bar items cycle mode and brightness") {
  State s = in_settings(Item::LedBar);
  REQUIRE(std::strcmp(item_name(Item::LedBar), "LED bar") == 0);
  REQUIRE(std::strcmp(item_value(Item::LedBar, s.settings), "CO2") == 0);
  handle(s, Input::Middle);
  REQUIRE(std::strcmp(item_value(Item::LedBar, s.settings), "PM2.5") == 0);
  handle(s, Input::Middle);
  REQUIRE(std::strcmp(item_value(Item::LedBar, s.settings), "GO IAQS") == 0);
  handle(s, Input::Middle);
  REQUIRE(std::strcmp(item_value(Item::LedBar, s.settings), "Off") == 0);

  s = in_settings(Item::LedLevel);
  REQUIRE(std::strcmp(item_value(Item::LedLevel, s.settings), "Max") == 0);
  handle(s, Input::Middle);
  REQUIRE(std::strcmp(item_value(Item::LedLevel, s.settings), "Low") == 0);
  handle(s, Input::Middle);
  REQUIRE(std::strcmp(item_value(Item::LedLevel, s.settings), "Med") == 0);
}

TEST_CASE("Alert item toggles On and Off, starting On") {
  State s = in_settings(Item::Alert);
  REQUIRE(std::strcmp(item_name(Item::Alert), "Unhealthy alert") == 0);
  REQUIRE(std::strcmp(item_value(Item::Alert, s.settings), "On") == 0);
  Result r = handle(s, Input::Middle);
  REQUIRE(r.settings_changed);
  REQUIRE_FALSE(s.settings.alert);
  REQUIRE(std::strcmp(item_value(Item::Alert, s.settings), "Off") == 0);
  handle(s, Input::Middle);
  REQUIRE(s.settings.alert);
}

TEST_CASE("Refresh item is named Display refresh") {
  REQUIRE(std::strcmp(item_name(Item::Refresh), "Display refresh") == 0);
}

TEST_CASE("Temperature has one decimal") {
  char out[16];
  format_temp(out, sizeof(out), 23.84f);
  REQUIRE(std::strcmp(out, "23.8") == 0);
  format_temp(out, sizeof(out), -9.5f);
  REQUIRE(std::strcmp(out, "-9.5") == 0);
  format_temp(out, sizeof(out), 125.0f);
  REQUIRE(std::strcmp(out, "125.0") == 0);
}

TEST_CASE("Plot span cycles 1 h, 24 h, 7 d and starts at 1 h") {
  State s = in_settings(Item::PlotSpan);
  REQUIRE(std::strcmp(item_name(Item::PlotSpan), "Plot span") == 0);
  REQUIRE(std::strcmp(item_value(Item::PlotSpan, s.settings), "1 h") == 0);
  for (const char *expected : {"24 h", "7 d", "1 h"}) {
    const Result r = handle(s, Input::Middle);
    REQUIRE(r.settings_changed);
    REQUIRE(r.redraw == Redraw::Partial);
    REQUIRE(std::strcmp(item_value(Item::PlotSpan, s.settings), expected) == 0);
  }
}

TEST_CASE("Every plot span holds the same number of points") {
  for (int i = 0; i < kSpanCount; ++i) {
    REQUIRE(kSpanSeconds[i] % Trend::kPoints == 0);
  }
  REQUIRE(kSpanSeconds[0] / Trend::kPoints == 20);
  REQUIRE(kSpanSeconds[2] / Trend::kPoints == 56 * 60);
}

TEST_CASE("Sensor status names every sensor that is missing or not reading") {
  Readings r;
  r.co2_present = r.co2_ok = true;
  r.pm_present = r.pm_ok = true;
  r.th_present = r.th_ok = true;
  r.gas_present = true;
  r.hpa_present = r.hpa_ok = true;
  char out[48];
  sensor_status(out, sizeof(out), r);
  REQUIRE(std::strcmp(out, "All OK") == 0);

  r.pm_present = false;
  r.th_ok = false;
  sensor_status(out, sizeof(out), r);
  REQUIRE(std::strcmp(out, "Check PM2.5, T/RH") == 0);

  r = Readings{};
  sensor_status(out, sizeof(out), r);
  REQUIRE(std::strcmp(out, "Check CO2, PM2.5, T/RH, VOC, hPa") == 0);
}

TEST_CASE("Faces follow the LED colour of each level") {
  // CO2: green 1-2, yellow 3, orange 4-5, red 6-7, purple 8, brown 9.
  const int co2_faces[] = {0, 0, 1, 2, 2, 3, 3, 4, 5};
  for (int step = 1; step <= 9; ++step) {
    REQUIRE(co2_face(step) == co2_faces[step - 1]);
  }
  // PM2.5: green 1-2, yellow 3-4, orange 5-6, red 7-8, purple 9, brown 10.
  const int pm_faces[] = {0, 0, 1, 1, 2, 2, 3, 3, 4, 5};
  for (int step = 1; step <= 10; ++step) {
    REQUIRE(pm25_face(step) == pm_faces[step - 1]);
  }
  REQUIRE(co2_face(0) == -1);
  REQUIRE(pm25_face(0) == -1);
}

namespace {
constexpr int64_t kDay = 86400;
// 2024-10-04 (a Friday), 14:37:20 local.
constexpr int64_t kNowLocal = 20000 * kDay + 14 * 3600 + 37 * 60 + 20;
} // namespace

TEST_CASE("Clock ticks fall on clock boundaries inside the span, oldest first") {
  int64_t ticks[8];
  char label[16];
  REQUIRE(clock_tick_step(0) == 15 * 60);
  REQUIRE(clock_tick_step(1) == 6 * 3600);
  REQUIRE(clock_tick_step(2) == kDay);

  int n = clock_ticks(kNowLocal, 3600, clock_tick_step(0), ticks, 8);
  REQUIRE(n == 4);
  clock_tick_label(label, sizeof(label), ticks[0], clock_tick_step(0));
  REQUIRE(std::strcmp(label, "13:45") == 0);
  clock_tick_label(label, sizeof(label), ticks[3], clock_tick_step(0));
  REQUIRE(std::strcmp(label, "14:30") == 0);

  n = clock_ticks(kNowLocal, 86400, clock_tick_step(1), ticks, 8);
  REQUIRE(n == 4);
  clock_tick_label(label, sizeof(label), ticks[0], clock_tick_step(1));
  REQUIRE(std::strcmp(label, "18:00") == 0);
  clock_tick_label(label, sizeof(label), ticks[1], clock_tick_step(1));
  REQUIRE(std::strcmp(label, "00:00") == 0);

  n = clock_ticks(kNowLocal, 7 * 86400, clock_tick_step(2), ticks, 8);
  REQUIRE(n == 7);
  clock_tick_label(label, sizeof(label), ticks[6], clock_tick_step(2));
  REQUIRE(std::strcmp(label, "Fri") == 0);
  clock_tick_label(label, sizeof(label), ticks[0], clock_tick_step(2));
  REQUIRE(std::strcmp(label, "Sat") == 0);
}

TEST_CASE("UTC offset comes from the local clock time of a UTC instant") {
  const int64_t day = 20000 * kDay;
  REQUIRE(utc_offset_s(day + 7 * 3600, 14, 0, 0) == 7 * 3600);
  REQUIRE(utc_offset_s(day + 20 * 3600, 3, 0, 0) == 7 * 3600);
  REQUIRE(utc_offset_s(day + 2 * 3600, 21, 0, 0) == -5 * 3600);
  REQUIRE(utc_offset_s(day + 10 * 3600, 15, 30, 0) == 5 * 3600 + 30 * 60);
}

TEST_CASE("WiFi setup asks App or Hotspot first") {
  State s = in_settings(Item::WifiSetup);
  s.setup_hotspot = true; // left from an earlier visit
  Result r = handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::SetupChoice);
  REQUIRE_FALSE(s.setup_hotspot); // App is the default
  REQUIRE_FALSE(r.open_portal);
  REQUIRE(r.redraw == Redraw::Fast);

  r = handle(s, Input::Right);
  REQUIRE(s.setup_hotspot);
  REQUIRE(r.redraw == Redraw::Partial);
  r = handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::WifiSetup);
  REQUIRE(s.setup_hotspot);
  REQUIRE(r.open_portal);
}

TEST_CASE("WiFi setup opens over BLE; left / right switch, middle goes back") {
  State s = in_settings(Item::WifiSetup);
  REQUIRE(std::strcmp(item_name(Item::WifiSetup), "WiFi setup") == 0);
  REQUIRE(std::strcmp(item_value(Item::WifiSetup, s.settings), "Open") == 0);
  handle(s, Input::Middle);
  Result r = handle(s, Input::Middle); // App
  REQUIRE(s.screen == Screen::WifiSetup);
  REQUIRE_FALSE(s.setup_hotspot);
  REQUIRE(r.open_portal);
  REQUIRE_FALSE(r.close_portal);
  REQUIRE_FALSE(r.settings_changed);
  REQUIRE(r.redraw == Redraw::Fast);

  r = handle(s, Input::Right);
  REQUIRE(s.screen == Screen::WifiSetup);
  REQUIRE(s.setup_hotspot);
  REQUIRE(r.switch_portal);
  REQUIRE_FALSE(r.close_portal);
  REQUIRE(r.redraw == Redraw::Fast);

  r = handle(s, Input::Left);
  REQUIRE_FALSE(s.setup_hotspot);
  REQUIRE(r.switch_portal);

  r = handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::Settings);
  REQUIRE(item_at(s, s.item) == Item::WifiSetup);
  REQUIRE(r.close_portal);
  REQUIRE_FALSE(r.switch_portal);
  REQUIRE(r.redraw == Redraw::Fast);
}

TEST_CASE("Connection Offline turns WiFi off and asks for a restart") {
  State s = in_settings(Item::Wifi);
  REQUIRE(std::strcmp(item_name(Item::Wifi), "Connection") == 0);
  REQUIRE(std::strcmp(item_value(Item::Wifi, s.settings), "Online") == 0);
  handle(s, Input::Middle);
  handle(s, Input::Right);
  Result r = handle(s, Input::Middle);
  REQUIRE(s.settings.offline);
  REQUIRE(r.settings_changed);
  REQUIRE(r.restart);
  REQUIRE(std::strcmp(item_value(Item::Wifi, s.settings), "Offline") == 0);

  s = in_settings(Item::WifiSetup);
  s.settings.offline = true;
  handle(s, Input::Middle);
  r = handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::WifiSetup);
  REQUIRE_FALSE(r.open_portal);
  r = handle(s, Input::Right);
  REQUIRE_FALSE(r.switch_portal);
}

TEST_CASE("Cloud toggles without a restart and starts on") {
  State s = in_settings(Item::Cloud);
  REQUIRE(std::strcmp(item_name(Item::Cloud), "Cloud") == 0);
  REQUIRE(std::strcmp(item_value(Item::Cloud, s.settings), "On") == 0);
  handle(s, Input::Middle);
  handle(s, Input::Right);
  const Result r = handle(s, Input::Middle);
  REQUIRE_FALSE(s.settings.cloud);
  REQUIRE(r.settings_changed);
  REQUIRE_FALSE(r.restart);
  REQUIRE(std::strcmp(item_value(Item::Cloud, s.settings), "Off") == 0);
}

TEST_CASE("WiFi, Cloud and Layout ask on a Confirm page; No is the default") {
  for (Item item : {Item::Wifi, Item::Cloud, Item::Layout}) {
    State s = in_settings(item);
    const Settings before = s.settings;
    REQUIRE(needs_confirm(item));
    Result r = handle(s, Input::Middle);
    REQUIRE(s.screen == Screen::Confirm);
    REQUIRE(s.confirm_item == item);
    REQUIRE_FALSE(s.confirm_yes);
    REQUIRE_FALSE(r.settings_changed);
    REQUIRE(r.redraw == Redraw::Fast);
    REQUIRE(std::strlen(confirm_question(item, s.settings)) > 0);
    REQUIRE(std::strlen(confirm_detail(item, s.settings)) > 0);

    r = handle(s, Input::Right);
    REQUIRE(s.confirm_yes);
    REQUIRE(r.redraw == Redraw::Partial);
    r = handle(s, Input::Left);
    REQUIRE_FALSE(s.confirm_yes);

    r = handle(s, Input::Middle); // No
    REQUIRE(s.screen == Screen::Settings);
    REQUIRE(item_at(s, s.item) == item);
    REQUIRE_FALSE(r.settings_changed);
    REQUIRE_FALSE(r.restart);
    REQUIRE(s.settings.offline == before.offline);
    REQUIRE(s.settings.cloud == before.cloud);
    REQUIRE(s.settings.minimal == before.minimal);
  }
  for (Item item : {Item::Frontlight, Item::TempUnit, Item::Theme}) {
    REQUIRE_FALSE(needs_confirm(item));
  }
}

TEST_CASE("Confirm questions follow the current value") {
  Settings s;
  REQUIRE(std::strcmp(confirm_question(Item::Wifi, s), "Go offline?") == 0);
  s.offline = true;
  REQUIRE(std::strcmp(confirm_question(Item::Wifi, s), "Go online?") == 0);
  REQUIRE(std::strcmp(confirm_question(Item::Cloud, s), "Disable cloud?") == 0);
  s.minimal = true;
  REQUIRE(std::strcmp(confirm_question(Item::Layout, s), "Switch to Full layout?") == 0);
}

TEST_CASE("Hold goes back to Home from every page") {
  State s;
  REQUIRE(handle(s, Input::Hold).redraw == Redraw::Full); // a full refresh on Home
  s.view = View::Pm25;
  REQUIRE(handle(s, Input::Hold).redraw == Redraw::Full);
  REQUIRE(s.screen == Screen::Home);
  REQUIRE(s.view == View::Summary);

  s = in_settings(Item::Theme);
  s.view = View::Pm25;
  Result r = handle(s, Input::Hold);
  REQUIRE(s.screen == Screen::Home);
  REQUIRE(s.view == View::Pm25);
  REQUIRE(r.redraw == Redraw::Fast);
  REQUIRE_FALSE(r.close_portal);
  REQUIRE_FALSE(r.settings_changed);

  s = in_settings(Item::WifiSetup);
  handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::SetupChoice);
  r = handle(s, Input::Hold);
  REQUIRE(s.screen == Screen::Home);
  REQUIRE_FALSE(r.close_portal);

  s = in_settings(Item::WifiSetup);
  handle(s, Input::Middle);
  handle(s, Input::Middle);
  r = handle(s, Input::Hold);
  REQUIRE(s.screen == Screen::Home);
  REQUIRE(r.close_portal);

  s = in_settings(Item::Cloud);
  handle(s, Input::Middle);
  handle(s, Input::Right);
  r = handle(s, Input::Hold);
  REQUIRE(s.screen == Screen::Home);
  REQUIRE_FALSE(r.settings_changed);
  REQUIRE(s.settings.cloud);
}

TEST_CASE("GO IAQS sub-scores follow the white paper examples") {
  REQUIRE(goiaqs_pm25(6.0f) == 9);
  REQUIRE(goiaqs_pm25(12.0f) == 7);
  REQUIRE(goiaqs_pm25(15.0f) == 6);
  REQUIRE(goiaqs_pm25(20.0f) == 5);
  REQUIRE(goiaqs_pm25(22.0f) == 5);
  REQUIRE(goiaqs_pm25(25.0f) == 4);
  REQUIRE(goiaqs_pm25(75.0f) == 1);
  REQUIRE(goiaqs_pm25(80.0f) == 1);
  REQUIRE(goiaqs_pm25(0.0f) == 10);
  REQUIRE(goiaqs_pm25(250.0f) == 0);
  REQUIRE(goiaqs_co2(420) == 10);
  REQUIRE(goiaqs_co2(500) == 10);
  REQUIRE(goiaqs_co2(900) == 7);
  REQUIRE(goiaqs_co2(950) == 6);
  REQUIRE(goiaqs_co2(1000) == 6);
  REQUIRE(goiaqs_co2(1100) == 6);
  REQUIRE(goiaqs_co2(1200) == 5);
  REQUIRE(goiaqs_co2(2500) == 2);
  REQUIRE(goiaqs_co2(6000) == 0);
}

TEST_CASE("GO IAQS score: the worst sub-score, one lower when all are equal and not Good") {
  const int worst[] = {5, 5, 5, 3};
  REQUIRE(goiaqs_score(worst, 4) == 3);
  const int equal[] = {7, 7, 7, 7};
  REQUIRE(goiaqs_score(equal, 4) == 6);
  const int simulator[] = {7, 6};
  REQUIRE(goiaqs_score(simulator, 2) == 6);
  const int good[] = {8, 8};
  REQUIRE(goiaqs_score(good, 2) == 8);
  const int one[] = {-1, 5};
  REQUIRE(goiaqs_score(one, 2) == 5);
  const int none[] = {-1, -1};
  REQUIRE(goiaqs_score(none, 2) == -1);
  REQUIRE(std::string(goiaqs_category(8)) == "Good");
  REQUIRE(std::string(goiaqs_category(7)) == "Moderate");
  REQUIRE(std::string(goiaqs_category(3)) == "Unhealthy");
  REQUIRE(goiaqs_letter(4) == 'B');
  REQUIRE(goiaqs_letter(0) == 'Z');
}

TEST_CASE("GO IAQS takes the Summary slot of the better reading") {
  REQUIRE(goiaqs_summary_slot(-1, -1, 0) == -1);
  REQUIRE(goiaqs_summary_slot(9, 6, -1) == 1);  // PM2.5 better
  REQUIRE(goiaqs_summary_slot(4, 8, -1) == 0);  // CO2 better
  REQUIRE(goiaqs_summary_slot(7, -1, -1) == 0); // no CO2
  REQUIRE(goiaqs_summary_slot(-1, 7, -1) == 1); // no PM2.5
  REQUIRE(goiaqs_summary_slot(6, 6, -1) == 1);  // tie, no previous: PM2.5
  REQUIRE(goiaqs_summary_slot(6, 6, 0) == 0);   // tie keeps the previous slot
  REQUIRE(goiaqs_summary_slot(6, 6, 1) == 1);
}

TEST_CASE("CO2 calibration and Firmware update confirm, then open the Status page") {
  for (Item item : {Item::Co2Calibration, Item::FirmwareUpdate}) {
    State s = in_settings(item);
    handle(s, Input::Middle);
    REQUIRE(s.screen == Screen::Confirm);
    Result r = handle(s, Input::Middle); // No is chosen first
    REQUIRE(s.screen == Screen::Settings);
    REQUIRE_FALSE(r.start_calibration);
    REQUIRE_FALSE(r.start_update);

    handle(s, Input::Middle);
    handle(s, Input::Right);
    r = handle(s, Input::Middle);
    REQUIRE(s.screen == Screen::Status);
    REQUIRE(s.status_item == item);
    REQUIRE(r.start_calibration == (item == Item::Co2Calibration));
    REQUIRE(r.start_update == (item == Item::FirmwareUpdate));
    REQUIRE_FALSE(r.settings_changed);

    REQUIRE_FALSE(r.leave_calibration);
    r = handle(s, Input::Left); // ignored on the Status page
    REQUIRE(s.screen == Screen::Status);
    REQUIRE(r.redraw == Redraw::None);
    r = handle(s, Input::Middle);
    REQUIRE(s.screen == Screen::Settings);
    REQUIRE(r.leave_calibration == (item == Item::Co2Calibration));
  }
}

TEST_CASE("CO2 ABC cycles 1, 8, 30, 90, 180 days and Off; 8 days by default") {
  State s = in_settings(Item::Co2Abc);
  REQUIRE(s.group == Group::Maintenance);
  REQUIRE(std::strcmp(item_name(Item::Co2Abc), "CO2 ABC") == 0);
  REQUIRE(std::strcmp(item_value(Item::Co2Abc, s.settings), "8 days") == 0);
  for (const char *expected : {"30 days", "90 days", "180 days", "Off", "1 day", "8 days"}) {
    const Result r = handle(s, Input::Middle);
    REQUIRE(r.settings_changed);
    REQUIRE(std::strcmp(item_value(Item::Co2Abc, s.settings), expected) == 0);
  }
  REQUIRE(kAbcDays[kAbcCount - 1] == 0);
}

TEST_CASE("PM2.5 unit switches between ug/m3 and US AQI") {
  State s = in_settings(Item::PmUnit);
  REQUIRE(s.group == Group::Display);
  REQUIRE(std::strcmp(item_name(Item::PmUnit), "PM2.5 unit") == 0);
  REQUIRE(std::strcmp(item_value(Item::PmUnit, s.settings), "Âµg/mÂ³") == 0);
  const Result r = handle(s, Input::Middle);
  REQUIRE(r.settings_changed);
  REQUIRE(s.settings.us_aqi);
  REQUIRE(std::strcmp(item_value(Item::PmUnit, s.settings), "US AQI") == 0);
}

TEST_CASE("Factory reset asks first, then resets") {
  State s = in_settings(Item::FactoryReset);
  REQUIRE(s.group == Group::Maintenance);
  handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::Confirm);
  REQUIRE(std::strcmp(confirm_question(Item::FactoryReset, s.settings), "Factory reset?") == 0);
  REQUIRE(std::strlen(item_value(Item::FactoryReset, s.settings)) == 0); // name only, as Exit
  REQUIRE(std::strlen(item_value(Item::Exit, s.settings)) == 0);
  handle(s, Input::Right);
  const Result r = handle(s, Input::Middle);
  REQUIRE(r.factory_reset);
}

TEST_CASE("Touch test counts each pad; Hold returns to Settings") {
  State s = in_settings(Item::TouchTest);
  handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::TouchTest);
  handle(s, Input::Left);
  handle(s, Input::Middle);
  handle(s, Input::Middle);
  const Result r = handle(s, Input::Right);
  REQUIRE(r.redraw == Redraw::Partial);
  REQUIRE(s.touch_counts[0] == 1);
  REQUIRE(s.touch_counts[1] == 2);
  REQUIRE(s.touch_counts[2] == 1);
  handle(s, Input::Hold);
  REQUIRE(s.screen == Screen::Settings);
  handle(s, Input::Middle); // opens again with the counts cleared
  REQUIRE(s.touch_counts[1] == 0);
}

TEST_CASE("Pad LEDs cycle the timeout") {
  Result r;
  State s = in_settings(Item::PadLeds);
  REQUIRE(std::strcmp(item_value(Item::PadLeds, s.settings), "Always on") == 0);
  for (const char *expected : {"10 s", "30 s", "60 s", "Always on"}) {
    r = handle(s, Input::Middle);
    REQUIRE(r.settings_changed);
    REQUIRE(std::strcmp(item_value(Item::PadLeds, s.settings), expected) == 0);
  }
}

TEST_CASE("Reset settings asks first, then restores the defaults but the connection") {
  State s = in_settings(Item::ResetSettings);
  REQUIRE(s.group == Group::Maintenance);
  REQUIRE(std::strcmp(item_name(Item::ResetSettings), "Reset settings") == 0);
  s.settings.dark = true;
  s.settings.led_mode = kLedModeGoIaqs;
  s.settings.offline = true;
  s.settings.cloud = false;
  s.view = View::Score;
  handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::Confirm);
  REQUIRE(std::strcmp(confirm_question(Item::ResetSettings, s.settings), "Reset settings?") == 0);
  REQUIRE(std::strcmp(confirm_detail(Item::ResetSettings, s.settings),
                      "Restores every setting to its default.") == 0);
  handle(s, Input::Right);
  const Result r = handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::Settings);
  REQUIRE(s.group == Group::Maintenance);
  REQUIRE(r.settings_changed);
  REQUIRE(r.redraw == Redraw::Full);
  REQUIRE_FALSE(r.factory_reset);
  REQUIRE_FALSE(s.settings.dark);
  REQUIRE(s.settings.led_mode == kLedModeCo2);
  REQUIRE(s.settings.offline);
  REQUIRE_FALSE(s.settings.cloud);
  REQUIRE(s.view == View::Summary); // Score is not shown without GO IAQS
}

TEST_CASE("Hold on the CO2 calibration page goes Home and cancels a waiting calibration") {
  State s = in_settings(Item::Co2Calibration);
  handle(s, Input::Middle);
  handle(s, Input::Right);
  handle(s, Input::Middle);
  REQUIRE(s.screen == Screen::Status);
  const Result r = handle(s, Input::Hold);
  REQUIRE(s.screen == Screen::Home);
  REQUIRE(r.leave_calibration);

  State t = in_settings(Item::Frontlight);
  REQUIRE_FALSE(handle(t, Input::Hold).leave_calibration);
}
