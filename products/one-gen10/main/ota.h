/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_OTA_H
#define ONE_GEN10_OTA_H

// Starts the network task: joins WiFi with the saved credentials, marks a
// freshly updated image valid once WiFi works (the bootloader rolls back an
// image that never does), starts the clock (SNTP), then checks the
// AirGradient server for a firmware update every board::kOtaCheckIntervalMs
// and restarts into a new image.
// NVS must be initialised already.
void ota_start();

#endif // ONE_GEN10_OTA_H
