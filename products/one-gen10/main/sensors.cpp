/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "sensors.h"

#include <atomic>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "esp_timer.h"
#include "freertos/task.h"

#include "ag_i2c.h"
#include "airgradient_uart.h"
#include "drivers/pms5003/pms5003.h"
#include "drivers/s12/s12.h"
#include "drivers/s8/s8.h"
#include "drivers/sgp41/sgp41.h"
#include "drivers/sht40/sht40.h"
#include "drivers/spl07_003/spl07_003.h"
#include "drivers/sps30/sps30.h"
#include "sensirion_gas_index_algorithm.h"

#include "board_config.h"
#include "readings.h"

static constexpr const char *TAG = "sensors";

namespace {

constexpr uint32_t kTaskStack = 6144;
constexpr uint32_t kCalPollMs = 5000; // as SensorManager::calibrate_co2()
constexpr int kCalPolls = 12;
constexpr uint32_t kCalDelayMs = 60000; // from the request to the start

i2c_master_bus_handle_t s_bus = nullptr;
SHT40 *s_sht = nullptr;
SGP41 *s_sgp = nullptr;
SPL07_003 *s_spl = nullptr;
CO2Sensor *s_co2 = nullptr;
S8 *s_s8 = nullptr; // s_co2 when it is an S88
std::atomic<int64_t> s_cal_requested_us{0};
std::atomic<int> s_abc_hours{-1}; // requested ABC period; -1: none yet
std::atomic<int64_t> s_cal_started_us{0};
std::atomic<CalState> s_cal_state{CalState::Idle};
PMSensor *s_pm = nullptr;

GasIndexAlgorithmParams s_voc_params;
GasIndexAlgorithmParams s_nox_params;
int s_voc_index = 0;
int s_nox_index = 0;
int s_voc_raw = MeasuresInvalid::TVOC; // last raw SGP41 values
int s_nox_raw = MeasuresInvalid::NOX;

bool present(uint8_t addr) { return i2c_device_present(s_bus, addr, board::kI2cProbeTimeoutMs); }

// Keeps the driver when init() succeeds; deletes it and returns nullptr otherwise.
template <typename T> T *keep_if_init(T *sensor) {
  if (sensor->init()) {
    return sensor;
  }
  delete sensor;
  return nullptr;
}

AirgradientUART *open_uart(int port, int rx, int tx) {
  auto *uart = new AirgradientUART(port, rx, tx);
  if (!uart->begin(board::kSensorBaud)) {
    delete uart;
    return nullptr;
  }
  return uart;
}

CO2Sensor *find_co2() {
  if (present(S12::ADDRESS_DEFAULT)) {
    if (auto *s12 = keep_if_init(new S12(s_bus))) {
      return s12;
    }
  }
  AirgradientUART *uart = open_uart(UART_NUM_1, board::kCo2Rx, board::kCo2Tx);
  if (uart == nullptr) {
    return nullptr;
  }
  auto *s8 = new S8(*uart);
  if (s8->init()) {
    s_s8 = s8;
    return s8;
  }
  delete s8;
  uart->end();
  delete uart;
  return nullptr;
}

PMSensor *find_pm() {
  if (present(board::kSps30Addr)) {
    if (auto *sps = keep_if_init(new SPS30(s_bus))) {
      return sps;
    }
  }
  AirgradientUART *uart = open_uart(UART_NUM_0, board::kPmRx, board::kPmTx);
  if (uart == nullptr) {
    return nullptr;
  }
  auto *pms = new PMS5003(*uart);
  if (pms->init()) {
    return pms;
  }
  delete pms;
  uart->end();
  delete uart;
  return nullptr;
}

void detect() {
  vTaskDelay(pdMS_TO_TICKS(board::kSensorPowerUpMs));
  if (present(SHT40::ADDRESS_DEFAULT)) {
    s_sht = keep_if_init(new SHT40(s_bus));
  }
  if (present(SGP41::ADDRESS)) {
    s_sgp = keep_if_init(new SGP41(s_bus));
  }
  if (present(SPL07_003::ADDRESS_SDO_VDD)) {
    s_spl = keep_if_init(new SPL07_003(s_bus, SPL07_003::ADDRESS_SDO_VDD));
  } else if (present(SPL07_003::ADDRESS_SDO_GND)) {
    s_spl = keep_if_init(new SPL07_003(s_bus, SPL07_003::ADDRESS_SDO_GND));
  }
  s_co2 = find_co2();
  s_pm = find_pm();
  ESP_LOGI(TAG, "sht40=%d sgp41=%d spl07=%d co2=%d pm=%d", s_sht != nullptr, s_sgp != nullptr,
           s_spl != nullptr, s_co2 != nullptr, s_pm != nullptr);
}

void sample_sgp41() {
  if (s_sgp == nullptr) {
    return;
  }
  TVOCNOxData raw;
  if (!s_sgp->read(raw) || !raw.is_tvoc_raw_valid() || !raw.is_nox_raw_valid()) {
    return;
  }
  int32_t voc = 0;
  int32_t nox = 0;
  GasIndexAlgorithm_process(&s_voc_params, raw.tvoc_raw, &voc);
  GasIndexAlgorithm_process(&s_nox_params, raw.nox_raw, &nox);
  // The algorithm reports 0 until its start-up phase is over.
  s_voc_index = static_cast<int>(voc);
  s_nox_index = static_cast<int>(nox);
  s_voc_raw = raw.tvoc_raw;
  s_nox_raw = raw.nox_raw;
}

void publish() {
  Readings r;
  CO2Data co2;
  PMData pm;
  TempHumData th;
  PressureData p;
  r.co2_present = s_co2 != nullptr;
  r.pm_present = s_pm != nullptr;
  r.th_present = s_sht != nullptr;
  r.gas_present = s_sgp != nullptr;
  r.hpa_present = s_spl != nullptr;
  r.co2_ok = s_co2 != nullptr && s_co2->read(co2) && co2.is_valid();
  r.co2 = co2.co2;
  r.pm_ok = s_pm != nullptr && s_pm->read(pm) && pm.is_pm_25_valid();
  r.pm25 = pm.pm_25;
  r.th_ok = s_sht != nullptr && s_sht->read(th) && th.is_temp_valid() && th.is_hum_valid();
  r.temp_c = th.temperature;
  r.rh = th.humidity;
  if (s_sgp != nullptr && r.th_ok) {
    s_sgp->set_compensation(th.temperature, th.humidity);
  }
  r.voc_ok = s_voc_index > 0;
  r.voc = s_voc_index;
  r.nox_ok = s_nox_index > 0;
  r.nox = s_nox_index;
  r.hpa_ok = s_spl != nullptr && s_spl->read(p) && p.is_pressure_valid();
  r.hpa = p.pressure;
  readings_set(r);

  Measures m;
  if (r.co2_ok) {
    m.co2 = co2;
  }
  if (r.pm_ok) {
    m.pm_a = pm;
  }
  if (r.th_ok) {
    m.temp_hum_a = th;
  }
  if (r.voc_ok) {
    m.tvoc_nox.tvoc_index = s_voc_index;
  }
  if (r.nox_ok) {
    m.tvoc_nox.nox_index = s_nox_index;
  }
  if (r.gas_present) {
    m.tvoc_nox.tvoc_raw = s_voc_raw;
    m.tvoc_nox.nox_raw = s_nox_raw;
  }
  if (r.hpa_ok) {
    m.pressure.pressure = p.pressure;
  }
  measures_set(m);
  ESP_LOGI(TAG, "co2=%d/%d pm25=%.1f/%d t=%.1f rh=%.0f/%d voc=%d nox=%d hpa=%.0f/%d", r.co2,
           r.co2_ok, static_cast<double>(r.pm25), r.pm_ok, static_cast<double>(r.temp_c),
           static_cast<double>(r.rh), r.th_ok, r.voc, r.nox, static_cast<double>(r.hpa), r.hpa_ok);
}

// Starts a requested calibration kCalDelayMs after the request and polls a running one
// (polls < 0: none). The S88 driver has its own calibration calls; the S12 uses the CO2Sensor
// ones.
void run_calibration(uint32_t &since_poll_ms, int &polls) {
  if (s_cal_state.load() == CalState::Waiting) {
    const int64_t now = esp_timer_get_time();
    if (now - s_cal_requested_us.load() < static_cast<int64_t>(kCalDelayMs) * 1000) {
      return;
    }
    s_cal_started_us = now;
    CalState waiting = CalState::Waiting;
    if (!s_cal_state.compare_exchange_strong(waiting, CalState::Running)) {
      return; // cancelled
    }
    bool started = false;
    if (s_s8 != nullptr) {
      started = s_s8->set_baseline_calibration();
    } else if (s_co2 != nullptr && s_co2->supports_calibration()) {
      started = s_co2->do_baseline_calibration(400);
    } else {
      s_cal_state = CalState::NoSensor;
      return;
    }
    s_cal_state = started ? CalState::Running : CalState::Failed;
    since_poll_ms = 0;
    polls = started ? 0 : -1;
    ESP_LOGI(TAG, "CO2 calibration started: %d", started);
    return;
  }
  if (polls < 0) {
    return; // none started by this task
  }
  since_poll_ms += board::kSgpSampleMs;
  if (since_poll_ms < kCalPollMs) {
    return;
  }
  since_poll_ms = 0;
  const bool done =
      s_s8 != nullptr ? s_s8->is_baseline_calibration_done() : s_co2->is_baseline_calibration_done();
  if (done) {
    s_cal_state = CalState::Done;
  } else if (++polls >= kCalPolls) {
    s_cal_state = CalState::Failed;
  }
  if (s_cal_state.load() != CalState::Running) {
    polls = -1;
    ESP_LOGI(TAG, "CO2 calibration %s", done ? "done" : "timed out");
  }
}

// Writes a newly requested ABC period to the S8 (the driver skips the write
// when the sensor already holds it).
void apply_abc(int &applied_hours) {
  const int hours = s_abc_hours.load();
  if (s_s8 == nullptr || hours < 0 || hours == applied_hours) {
    return;
  }
  if (s_s8->set_abc_period(hours)) {
    applied_hours = hours;
  } else {
    ESP_LOGW(TAG, "S8 ABC period not set");
  }
}

void sensor_task(void *) {
  detect();
  const float interval_s = board::kSgpSampleMs / 1000.0f;
  GasIndexAlgorithm_init_with_sampling_interval(&s_voc_params, GasIndexAlgorithm_ALGORITHM_TYPE_VOC,
                                                interval_s);
  GasIndexAlgorithm_init_with_sampling_interval(&s_nox_params, GasIndexAlgorithm_ALGORITHM_TYPE_NOX,
                                                interval_s);
  uint32_t since_publish_ms = board::kMeasureMs;
  uint32_t since_cal_poll_ms = 0;
  int cal_polls = -1;
  int abc_hours = -1;
  while (true) {
    apply_abc(abc_hours);
    sample_sgp41();
    run_calibration(since_cal_poll_ms, cal_polls);
    if (since_publish_ms >= board::kMeasureMs) {
      since_publish_ms = 0;
      publish();
    }
    vTaskDelay(pdMS_TO_TICKS(board::kSgpSampleMs));
    since_publish_ms += board::kSgpSampleMs;
  }
}

} // namespace

void sensors_start(i2c_master_bus_handle_t bus) {
  s_bus = bus;
  xTaskCreate(sensor_task, "sensors", kTaskStack, nullptr, 4, nullptr);
}

void sensors_calibrate_co2() {
  const CalState state = s_cal_state.load();
  if (state == CalState::Waiting || state == CalState::Running) {
    return;
  }
  if (s_s8 == nullptr && (s_co2 == nullptr || !s_co2->supports_calibration())) {
    s_cal_state = CalState::NoSensor;
    return;
  }
  s_cal_requested_us = esp_timer_get_time();
  s_cal_state = CalState::Waiting;
}

void sensors_cancel_co2_calibration() {
  CalState waiting = CalState::Waiting;
  s_cal_state.compare_exchange_strong(waiting, CalState::Idle);
}

CalState sensors_calibration_state() { return s_cal_state.load(); }

void sensors_set_abc_days(int days) { s_abc_hours = days * 24; }

int sensors_calibration_seconds_left() {
  const CalState state = s_cal_state.load();
  int64_t left_us = 0;
  if (state == CalState::Waiting) {
    left_us = static_cast<int64_t>(kCalDelayMs) * 1000 -
              (esp_timer_get_time() - s_cal_requested_us.load());
  } else if (state == CalState::Running) {
    left_us = static_cast<int64_t>(kCalPolls) * kCalPollMs * 1000 -
              (esp_timer_get_time() - s_cal_started_us.load());
  }
  return left_us > 0 ? static_cast<int>((left_us + 999999) / 1000000) : 0;
}
