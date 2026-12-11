/**
 * AirGradient OneOpenAir — Orchestrator tests
 *
 * Checks event delivery and watchdog timing while the event queue is busy or idle.
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include <catch2/catch_test_macros.hpp>

#include "ooa_event_queue_fixture.h"
#include "display/ooa_display_service.h"
#include "led/ooa_led_service.h"
#include "ooa_orchestrator.h"
#include "ooa_settings.h"
#include "fake_config_store.h"
#include "periodic_timer.h"
#include "sensor/ooa_sensor_producer.h"
#include "services/sensor_manager.h"
#include "touch/ooa_touch_service.h"

namespace {

TEST_CASE_METHOD(EventQueueFixture,
                 "OneOpenAir handles sensor and touch events and feeds the watchdog when due",
                 "[oneopenair][orchestrator]") {
  unsigned feeds = 0;
  PeriodicTimer timer([&feeds] { ++feeds; });
  Sensors sensors{};
  SensorProducer sensor_producer(events, sensors);
  LedService led_service;
  const gpio::Operations gpio_ops{};
  TouchService touch_service(gpio::Hal{gpio_ops});
  DisplayService display_service;
  FakeConfigStore store;
  Settings settings(store);
  Orchestrator orchestrator(
      events, {sensor_producer, touch_service, led_service, display_service, timer}, settings);
  REQUIRE(timer.start(100, rtos.now_ms));
  const Event event{.type = EventType::SensorDataReady,
                    .sensor_data = {.type = SensorType::Pressure, .pressure = {1001.0f}}};
  REQUIRE(RTOS::queue_send(events, &event));
  rtos.now_ms = 40;

  REQUIRE(orchestrator.process_next_event());
  CHECK(rtos.last_timeout_ms == 60);
  CHECK(feeds == 0);
  CHECK_FALSE(orchestrator.process_next_event());
  CHECK(rtos.last_timeout_ms == 60);
  CHECK(feeds == 1);

  rtos.now_ms = 200;
  REQUIRE(RTOS::queue_send(events, &event));
  REQUIRE(orchestrator.process_next_event());
  CHECK(rtos.last_timeout_ms == 0);
  CHECK(feeds == 2);

  const Event touch{.type = EventType::TouchChanged,
                    .touch = {TouchPad::Select, TouchAction::Pressed}};
  REQUIRE(RTOS::queue_send(events, &touch));
  rtos.now_ms = 300;
  REQUIRE(orchestrator.process_next_event());
  CHECK(feeds == 3);
}

} // namespace

TEST_CASE_METHOD(EventQueueFixture, "OneOpenAir loads settings at start and saves changes",
                 "[oneopenair][orchestrator]") {
  PeriodicTimer timer([] {});
  Sensors sensors{};
  SensorProducer sensor_producer(events, sensors);
  LedService led_service;
  const gpio::Operations gpio_ops{};
  TouchService touch_service(gpio::Hal{gpio_ops});
  DisplayService display_service;
  FakeConfigStore store;
  store.set_int("dri", 30);
  store.set_int("db", 67);
  Settings settings(store);
  REQUIRE(settings.load() == ConfigStoreResult::OK);
  Orchestrator orchestrator(
      events, {sensor_producer, touch_service, led_service, display_service, timer}, settings);
  (void)orchestrator.start(); // The host RTOS does not create a sensor task.
  CHECK(store.commit_count == 0);

  auto touch = [&](TouchPad pad, TouchAction action) {
    const Event event{.type = EventType::TouchChanged, .touch = {pad, action}};
    REQUIRE(RTOS::queue_send(events, &event));
    REQUIRE(orchestrator.process_next_event());
  };
  // Open Settings and Display, move to Frontlight and step it from Med to High.
  touch(TouchPad::Select, TouchAction::ShortPress);
  touch(TouchPad::Right, TouchAction::Pressed);
  touch(TouchPad::Select, TouchAction::ShortPress);
  touch(TouchPad::Right, TouchAction::Pressed);
  touch(TouchPad::Select, TouchAction::ShortPress);
  CHECK(store.commit_count == 1);
  int saved = 0;
  REQUIRE(store.get_int("db", saved) == ConfigStoreResult::OK);
  CHECK(saved == 100);
  CHECK(settings.data().display_refresh_interval == 30);

  // With cloud control the change is refused and the page shows the saved value.
  SettingsData cloud = settings.data();
  cloud.configuration_control = ConfigurationControl::Cloud;
  REQUIRE(settings.update(SettingsSource::Local, cloud) == SettingsUpdateResult::Applied);
  touch(TouchPad::Select, TouchAction::ShortPress);
  CHECK(settings.data().display_brightness == 100);
  CHECK(store.commit_count == 2);

  // Maintenance > Reset settings, Yes: every setting returns to its default.
  touch(TouchPad::Select, TouchAction::LongPress);  // Home
  touch(TouchPad::Select, TouchAction::ShortPress); // Settings
  touch(TouchPad::Left, TouchAction::Pressed);
  touch(TouchPad::Select, TouchAction::ShortPress); // Maintenance
  touch(TouchPad::Left, TouchAction::Pressed);
  touch(TouchPad::Select, TouchAction::ShortPress); // Reset settings
  touch(TouchPad::Right, TouchAction::Pressed);
  touch(TouchPad::Select, TouchAction::ShortPress); // Yes
  CHECK(settings.data() == SettingsData{});
  CHECK(store.commit_count == 3);
}
