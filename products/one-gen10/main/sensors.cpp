/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "sensors.h"

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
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

i2c_master_bus_handle_t s_bus = nullptr;
SHT40 *s_sht = nullptr;
SGP41 *s_sgp = nullptr;
SPL07_003 *s_spl = nullptr;
CO2Sensor *s_co2 = nullptr;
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

void sensor_task(void *) {
  detect();
  const float interval_s = board::kSgpSampleMs / 1000.0f;
  GasIndexAlgorithm_init_with_sampling_interval(&s_voc_params, GasIndexAlgorithm_ALGORITHM_TYPE_VOC,
                                                interval_s);
  GasIndexAlgorithm_init_with_sampling_interval(&s_nox_params, GasIndexAlgorithm_ALGORITHM_TYPE_NOX,
                                                interval_s);
  uint32_t since_publish_ms = board::kMeasureMs;
  while (true) {
    sample_sgp41();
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
