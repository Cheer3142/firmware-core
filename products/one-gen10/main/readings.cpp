/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "readings.h"

#include "freertos/FreeRTOS.h"

namespace {
portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
Readings s_readings;
Measures s_measures;
} // namespace

void readings_set(const Readings &r) {
  taskENTER_CRITICAL(&s_lock);
  const uint32_t seq = s_readings.seq + 1;
  s_readings = r;
  s_readings.seq = seq;
  taskEXIT_CRITICAL(&s_lock);
}

Readings readings_get() {
  taskENTER_CRITICAL(&s_lock);
  const Readings r = s_readings;
  taskEXIT_CRITICAL(&s_lock);
  return r;
}

void measures_set(const Measures &m) {
  taskENTER_CRITICAL(&s_lock);
  s_measures = m;
  taskEXIT_CRITICAL(&s_lock);
}

Measures measures_get() {
  taskENTER_CRITICAL(&s_lock);
  const Measures m = s_measures;
  taskEXIT_CRITICAL(&s_lock);
  return m;
}
