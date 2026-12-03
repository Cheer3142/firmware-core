/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "../services/wifi_manager.h"
#include "../services/wifi_station_service.h"
#include "fake_config_store.h"
#include "fake_wifi_hal.h"

namespace {

constexpr uint32_t kInterval = 30'000;
constexpr int kAuthFailed = 202; // WIFI_REASON_AUTH_FAIL, not retried by WifiManager

struct Rig {
  FakeWifiHal hal;
  FakeConfigStore store;
  WifiManager wifi{hal, store};
  WifiStationService station{wifi, WifiStationService::Config{kInterval}};
  std::vector<bool> changes;

  Rig() {
    station.set_on_change([this](bool connected) { changes.push_back(connected); });
  }

  void save_network() { REQUIRE(wifi.add_network("Home", "password1") == WifiStatus::Ok); }

  void join() {
    hal.sta_connected_cb();
    hal.got_ip_cb(0x0A00000AU);
  }
};

} // namespace

TEST_CASE("start joins the saved network and reports got-IP", "[wifi-station]") {
  Rig rig;
  rig.save_network();
  REQUIRE(rig.station.start(0) == WifiStatus::Ok);
  REQUIRE(rig.hal.last_mode_set == WifiMode::Sta);
  REQUIRE(rig.hal.connect_calls == 1);
  REQUIRE(rig.hal.last_ssid == "Home");
  REQUIRE_FALSE(rig.station.connected());

  rig.join();
  REQUIRE(rig.station.connected());
  REQUIRE(rig.changes == std::vector<bool>{true});
}

TEST_CASE("start with no saved network keeps trying on tick", "[wifi-station]") {
  Rig rig;
  REQUIRE(rig.station.start(0) == WifiStatus::NotFound);
  REQUIRE(rig.station.started());
  REQUIRE(rig.hal.connect_calls == 0);

  rig.save_network();
  rig.station.tick(kInterval - 1);
  REQUIRE(rig.hal.connect_calls == 0);
  rig.station.tick(kInterval);
  REQUIRE(rig.hal.connect_calls == 1);
}

TEST_CASE("a lost connection is retried every interval until it comes back", "[wifi-station]") {
  Rig rig;
  rig.save_network();
  rig.station.start(0);
  rig.join();

  rig.hal.sta_disconnected_cb(kAuthFailed);
  REQUIRE_FALSE(rig.station.connected());
  REQUIRE(rig.changes == std::vector<bool>{true, false});

  const int before = rig.hal.connect_calls;
  rig.station.tick(1000);
  REQUIRE(rig.hal.connect_calls == before); // within the interval of start()
  rig.station.tick(kInterval);
  REQUIRE(rig.hal.connect_calls == before + 1);
  rig.hal.sta_disconnected_cb(kAuthFailed); // that attempt fails too
  rig.station.tick(kInterval + 1000);
  REQUIRE(rig.hal.connect_calls == before + 1);
  rig.station.tick(2 * kInterval);
  REQUIRE(rig.hal.connect_calls == before + 2);

  rig.join();
  REQUIRE(rig.station.connected());
  rig.station.tick(3 * kInterval);
  REQUIRE(rig.hal.connect_calls == before + 2);
}

TEST_CASE("no tick attempts while held or before start", "[wifi-station]") {
  Rig rig;
  rig.save_network();
  rig.station.tick(kInterval);
  REQUIRE(rig.hal.connect_calls == 0);

  rig.station.start(0);
  rig.station.hold();
  REQUIRE(rig.station.held());
  rig.station.tick(5 * kInterval);
  REQUIRE(rig.hal.connect_calls == 1);
}

TEST_CASE("release takes the connection state from the caller", "[wifi-station]") {
  Rig rig;
  rig.save_network();
  rig.station.start(0);
  rig.join();
  rig.station.hold();

  SECTION("still connected: no attempt") {
    rig.station.release(10'000, true);
    REQUIRE_FALSE(rig.station.held());
    REQUIRE(rig.station.connected());
    rig.station.tick(10'001);
    REQUIRE(rig.hal.connect_calls == 1);
  }

  SECTION("dropped while held: one attempt at once") {
    rig.station.release(10'000, false);
    REQUIRE_FALSE(rig.station.connected());
    REQUIRE(rig.changes == std::vector<bool>{true, false});
    rig.station.tick(10'001);
    REQUIRE(rig.hal.connect_calls == 2);
    rig.station.tick(10'002);
    REQUIRE(rig.hal.connect_calls == 2);
  }

  SECTION("joined while held: counted as connected") {
    rig.hal.sta_disconnected_cb(kAuthFailed);
    REQUIRE_FALSE(rig.station.connected());
    rig.station.release(10'000, true);
    REQUIRE(rig.station.connected());
    REQUIRE(rig.changes == std::vector<bool>{true, false, true});
  }
}

TEST_CASE("release installs the station callbacks again", "[wifi-station]") {
  Rig rig;
  rig.save_network();
  rig.station.start(0);
  rig.station.hold();

  // Another owner (WiFi setup) replaces the callbacks while it holds the radio.
  bool other = false;
  rig.wifi.set_on_got_ip([&](uint32_t) { other = true; });
  rig.station.release(1000, false);

  rig.station.tick(1001);
  rig.join();
  REQUIRE_FALSE(other);
  REQUIRE(rig.station.connected());
}

TEST_CASE("the interval survives a wrapping millisecond clock", "[wifi-station]") {
  Rig rig;
  rig.save_network();
  const uint32_t start = 0xFFFFFFFFU - 1000;
  rig.station.start(start);
  rig.hal.sta_disconnected_cb(kAuthFailed);
  rig.station.tick(start + kInterval - 1); // wraps
  REQUIRE(rig.hal.connect_calls == 1);
  rig.station.tick(start + kInterval);
  REQUIRE(rig.hal.connect_calls == 2);
}
