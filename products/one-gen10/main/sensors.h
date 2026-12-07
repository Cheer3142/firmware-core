/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_SENSORS_H
#define ONE_GEN10_SENSORS_H

#include <cstdint>

#include "driver/i2c_master.h"

// Starts the sensor task on the shared I2C bus. It finds SHT40, SGP41, SPL07,
// a Senseair S12 (I2C) or S88 (UART1) and an SPS30 (I2C) or PMS5003 (UART0),
// samples the SGP41 every second and publishes all readings every
// board::kMeasureMs through readings_set().
void sensors_start(i2c_master_bus_handle_t bus);

// CO2 baseline calibration to 400 ppm (S88 or S12), run by the sensor task.
// Waiting: the request waits kCalDelayMs so the user can take the monitor
// outdoors and step away before the sensor takes its baseline.
enum class CalState : uint8_t { Idle, Waiting, Running, Done, Failed, NoSensor };

// Requests a calibration unless one is waiting or running; it starts after
// kCalDelayMs. The sensor task then polls the sensor every kCalPollMs and
// gives up after kCalPolls polls.
void sensors_calibrate_co2();
CalState sensors_calibration_state();
// Waiting: seconds until the calibration starts. Running: seconds until it
// gives up (kCalPolls * kCalPollMs from its start). Otherwise 0.
int sensors_calibration_seconds_left();

#endif // ONE_GEN10_SENSORS_H
