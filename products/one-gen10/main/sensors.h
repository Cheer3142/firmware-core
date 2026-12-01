/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_SENSORS_H
#define ONE_GEN10_SENSORS_H

#include "driver/i2c_master.h"

// Starts the sensor task on the shared I2C bus. It finds SHT40, SGP41, SPL07,
// a Senseair S12 (I2C) or S88 (UART1) and an SPS30 (I2C) or PMS5003 (UART0),
// samples the SGP41 every second and publishes all readings every
// board::kMeasureMs through readings_set().
void sensors_start(i2c_master_bus_handle_t bus);

#endif // ONE_GEN10_SENSORS_H
