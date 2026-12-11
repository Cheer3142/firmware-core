/**
 * AirGradient OneOpenAir — UI manager
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ooa_ui_manager.h"

#include <cmath>

namespace {

// Plot settings per trend view: decimals kept in Plot::points and the axis
// step in shown units.
struct PlotFormat {
  uint8_t decimals;
  uint16_t axis_step;
};
constexpr uint64_t MS_PER_MINUTE = 60 * 1000;
constexpr PlotFormat CO2_PLOT{0, 100};
constexpr PlotFormat PM25_PLOT{0, 5};
constexpr PlotFormat AQI_PLOT{0, 25};
constexpr PlotFormat TEMP_PLOT{1, 1};
constexpr PlotFormat RH_PLOT{0, 5};

Screen screen_for(ui_model::View view) {
  switch (view) {
  case ui_model::View::Co2:
    return Screen::Co2Glance;
  case ui_model::View::Pm25:
    return Screen::Pm25Glance;
  case ui_model::View::Co2Trend:
    return Screen::Co2Trend;
  case ui_model::View::Pm25Trend:
    return Screen::Pm25Trend;
  case ui_model::View::TempTrend:
    return Screen::TempTrend;
  case ui_model::View::RhTrend:
    return Screen::RhTrend;
  case ui_model::View::System:
    return Screen::System;
  case ui_model::View::Summary:
  case ui_model::View::Count:
    break;
  }
  return Screen::Summary;
}

const char *level_name(ui_model::View view, const Measures &readings) {
  switch (view) {
  case ui_model::View::Co2:
    if (readings.co2.is_valid()) {
      return ui_model::level_name(air_quality::co2_to_category(readings.co2.co2));
    }
    break;
  case ui_model::View::Pm25:
    if (readings.pm_a.is_pm_25_valid()) {
      const int aqi = air_quality::pm25_to_us_aqi(readings.pm_a.pm_25);
      return ui_model::level_name(air_quality::us_aqi_to_category(aqi));
    }
    break;
  default:
    break;
  }
  return "";
}

float to_fahrenheit(float celsius) { return celsius * 9.0f / 5.0f + 32.0f; }

// How the stored values of a trend are shown.
enum class PlotUnit : uint8_t { Stored, Fahrenheit, UsAqi };

float convert(float value, PlotUnit unit) {
  switch (unit) {
  case PlotUnit::Fahrenheit:
    return to_fahrenheit(value);
  case PlotUnit::UsAqi:
    return static_cast<float>(air_quality::pm25_to_us_aqi(value));
  case PlotUnit::Stored:
    break;
  }
  return value;
}

// unit converts the stored °C or µg/m³ values for the plot.
Plot make_plot(const Trend &trend, PlotFormat format, int plot_span,
               PlotUnit unit = PlotUnit::Stored) {
  Plot plot;
  plot.decimals = format.decimals;
  plot.axis_step = format.axis_step;
  plot.span_min = static_cast<uint16_t>(PLOT_SPAN_MINUTES[static_cast<size_t>(plot_span)]);
  const float scale = std::pow(10.0f, format.decimals);
  plot.count = static_cast<uint8_t>(trend.size());
  for (int i = 0; i < trend.size(); ++i) {
    float value = 0;
    if (!trend.at(i, value)) {
      plot.points[i] = Plot::GAP;
      continue;
    }
    value = convert(value, unit);
    plot.points[i] = static_cast<int16_t>(std::lround(value * scale));
  }
  return plot;
}

SettingsCarousel make_carousel(const ui_model::State &state) {
  SettingsCarousel carousel;
  carousel.position = static_cast<uint8_t>(state.item);
  carousel.count = static_cast<uint8_t>(ui_model::item_count(state.group));
  carousel.group = ui_model::group_name(state.group);
  for (int slot = 0; slot < SettingsCarousel::SLOTS; ++slot) {
    const ui_model::Item item = ui_model::item_at(state.group, state.item + slot - 1);
    carousel.names[slot] = ui_model::item_name(item);
    carousel.back[slot] = item == ui_model::Item::Back;
    carousel.values[slot] = ui_model::item_value(item, state.settings);
  }
  return carousel;
}

} // namespace

void UIManager::close_buckets(uint64_t now_ms) {
  for (size_t span = 0; span < PLOT_SPANS; ++span) {
    uint64_t &end_ms = _bucket_end_ms[span];
    const uint64_t length = bucket_ms(static_cast<int>(span));
    if (end_ms == 0) {
      end_ms = now_ms + length;
      continue;
    }
    // After a long pause, at most one span of gaps is needed.
    int closed = 0;
    while (now_ms >= end_ms && closed < Trend::POINTS) {
      for (auto &metric_trends : _trends) {
        metric_trends[span].close_bucket();
      }
      end_ms += length;
      ++closed;
    }
    if (now_ms >= end_ms) {
      end_ms = now_ms + length;
    }
  }
}

void UIManager::add_to_trends(Metric metric, float value) {
  for (Trend &trend : _trends[static_cast<size_t>(metric)]) {
    trend.add(value);
  }
}

void UIManager::set_device_info(const DeviceInfo &device) { _device = device; }

void UIManager::add_sample(const SensorData &sample, uint64_t now_ms) {
  close_buckets(now_ms);
  switch (sample.type) {
  case SensorType::CO2:
    if (sample.co2.is_valid()) {
      add_to_trends(Metric::Co2, static_cast<float>(sample.co2.co2));
    }
    break;
  case SensorType::PM:
    if (sample.pm.is_pm_25_valid()) {
      add_to_trends(Metric::Pm25, sample.pm.pm_25);
    }
    break;
  case SensorType::TempHum:
    if (sample.temp_hum.is_temp_valid()) {
      add_to_trends(Metric::Temp, sample.temp_hum.temperature);
    }
    if (sample.temp_hum.is_hum_valid()) {
      add_to_trends(Metric::Rh, sample.temp_hum.humidity);
    }
    break;
  case SensorType::Gas:
  case SensorType::Pressure:
    break;
  }
}

DisplayUpdate UIManager::build_update(const Measures &readings, uint64_t now_ms,
                                      ui_model::Redraw redraw) const {
  DisplayUpdate update{};
  DisplayValues &values = update.values;
  const SettingsData &settings = _state.settings;
  const int span = ui_model::plot_span_index(settings.plot_span);
  const bool fahrenheit = settings.temperature_unit == TemperatureUnit::Fahrenheit;
  const bool us_aqi = settings.pm_standard == PmStandard::UsAqi;
  values.screen = screen_for(_state.view);
  values.readings = readings;
  values.fahrenheit = fahrenheit;
  values.us_aqi = us_aqi;
  if (_state.page == ui_model::Page::Settings) {
    values.screen = Screen::Settings;
  } else if (_state.page == ui_model::Page::TouchTest) {
    values.screen = Screen::TouchTest;
  } else if (_state.page == ui_model::Page::Confirm) {
    values.screen = Screen::Confirm;
  } else {
    values.page = static_cast<uint8_t>(_state.view);
    values.page_count = static_cast<uint8_t>(ui_model::VIEW_COUNT);
  }
  switch (values.screen) {
  case Screen::Co2Glance:
  case Screen::Pm25Glance:
    values.data = GlanceData{level_name(_state.view, readings)};
    break;
  case Screen::Co2Trend:
    values.data = TrendData{make_plot(trend(Metric::Co2, span), CO2_PLOT, span)};
    break;
  case Screen::Pm25Trend:
    values.data =
        TrendData{us_aqi ? make_plot(trend(Metric::Pm25, span), AQI_PLOT, span, PlotUnit::UsAqi)
                         : make_plot(trend(Metric::Pm25, span), PM25_PLOT, span)};
    break;
  case Screen::TempTrend:
    values.data = TrendData{make_plot(trend(Metric::Temp, span), TEMP_PLOT, span,
                                      fahrenheit ? PlotUnit::Fahrenheit : PlotUnit::Stored)};
    break;
  case Screen::RhTrend:
    values.data = TrendData{make_plot(trend(Metric::Rh, span), RH_PLOT, span)};
    break;
  case Screen::System: {
    SystemData system{_device, static_cast<uint32_t>(now_ms / MS_PER_MINUTE)};
    ui_model::sensor_status(system.sensors, sizeof(system.sensors), readings);
    values.data = system;
    break;
  }
  case Screen::Settings:
    values.data = make_carousel(_state);
    break;
  case Screen::TouchTest: {
    TouchTestData touch_test;
    for (int pad = 0; pad < TouchTestData::PADS; ++pad) {
      touch_test.counts[pad] = _state.touch_counts[pad];
    }
    values.data = touch_test;
    break;
  }
  case Screen::Confirm:
    values.data =
        ConfirmData{ui_model::group_name(_state.group), ui_model::item_name(_state.confirm_item),
                    ui_model::confirm_question(_state.confirm_item),
                    ui_model::confirm_detail(_state.confirm_item), _state.confirm_yes};
    break;
  case Screen::Summary:
    break;
  }
  switch (redraw) {
  case ui_model::Redraw::None:
    break;
  case ui_model::Redraw::Partial:
    update.refresh = {Refresh::Partial, true};
    break;
  case ui_model::Redraw::Fast:
    update.refresh = {Refresh::Fast, true};
    break;
  case ui_model::Redraw::Full:
    update.refresh = {Refresh::Full, true};
    break;
  }
  return update;
}

ui_model::Result UIManager::handle_touch(const TouchEvent &touch) {
  switch (touch.action) {
  case TouchAction::Pressed:
    if (touch.pad == TouchPad::Left) {
      return ui_model::handle(_state, ui_model::Input::Left);
    }
    if (touch.pad == TouchPad::Right) {
      return ui_model::handle(_state, ui_model::Input::Right);
    }
    break;
  case TouchAction::ShortPress:
    if (touch.pad == TouchPad::Select) {
      return ui_model::handle(_state, ui_model::Input::Middle);
    }
    break;
  case TouchAction::LongPress:
    if (touch.pad == TouchPad::Select) {
      return ui_model::handle(_state, ui_model::Input::Hold);
    }
    break;
  }
  return {};
}
