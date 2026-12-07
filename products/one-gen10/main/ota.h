/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_OTA_H
#define ONE_GEN10_OTA_H

#include <cstdint>

// Marks a freshly updated image valid. The bootloader rolls back an image that
// is never marked, so the network task calls this once WiFi works (or at start
// in offline mode).
void ota_confirm_running_image();

// One update check against the AirGradient server. True when a new image is
// staged as the boot partition; the caller restarts into it.
bool ota_check(const char *serial);

// Progress of the latest update check, for the Status page.
enum class UpdateStage : uint8_t {
  Idle,
  Waiting,     // requested, the network task has not started it yet
  NoWifi,      // requested while WiFi is down or off
  Checking,    // asking the server
  Downloading, // writing the new image (UpdateStatus::percent)
  Applying,    // checking the image and setting the boot partition
  Done,        // staged; the network task restarts into it
  UpToDate,    // no newer image
  Failed,
};

struct UpdateStatus {
  UpdateStage stage = UpdateStage::Idle;
  uint8_t percent = 0;
};

// Asks the network task for an update check as soon as WiFi is up.
void ota_request();
// True once per request; the network task then runs ota_check().
bool ota_take_request();
// Ends a pending request without a check (no WiFi).
void ota_request_failed();
UpdateStatus ota_status();

#endif // ONE_GEN10_OTA_H
