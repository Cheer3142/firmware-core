/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_OTA_H
#define ONE_GEN10_OTA_H

// Marks a freshly updated image valid. The bootloader rolls back an image that
// is never marked, so the network task calls this once WiFi works (or at start
// in offline mode).
void ota_confirm_running_image();

// One update check against the AirGradient server. True when a new image is
// staged as the boot partition; the caller restarts into it.
bool ota_check(const char *serial);

#endif // ONE_GEN10_OTA_H
