/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_CLOCK_H
#define ONE_GEN10_CLOCK_H

#include <cstdint>

// Starts SNTP and sets the time zone board::kTimezone. Call once WiFi has an
// IP; later calls do nothing.
void clock_start();

// Local time (board::kTimezone) in seconds since 1970-01-01. False while the
// system time is unset: until the first SNTP sync after power-on. The time
// survives a software restart, so it stays set in offline mode after one.
bool clock_now_local(int64_t &local);

#endif // ONE_GEN10_CLOCK_H
