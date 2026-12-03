/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_READINGS_H
#define ONE_GEN10_READINGS_H

#include <cstdint>

#include "measures_types.h"

// Latest values from the sensor task. A field is used only when its *_ok flag
// is set; *_present says whether the sensor was found at start-up.
struct Readings {
  bool co2_present = false;
  bool co2_ok = false;
  int co2 = 0; // ppm
  bool pm_present = false;
  bool pm_ok = false;
  float pm25 = 0; // ug/m3
  bool th_present = false; // SHT40
  bool th_ok = false;
  float temp_c = 0;
  float rh = 0;
  bool gas_present = false; // SGP41, VOC and NOx
  bool voc_ok = false;
  int voc = 0; // VOC index
  bool nox_ok = false;
  int nox = 0; // NOx index
  bool hpa_present = false; // SPL07
  bool hpa_ok = false;
  float hpa = 0;
  uint32_t seq = 0; // increments on every update
};

void readings_set(const Readings &r);
Readings readings_get();

// Latest values in the AirGradient server format; a field the sensors did not
// read keeps its invalid value and is left out of the upload.
void measures_set(const Measures &m);
Measures measures_get();

#endif // ONE_GEN10_READINGS_H
