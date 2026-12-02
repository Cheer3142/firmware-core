/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_WIFI_STA_H
#define ONE_GEN10_WIFI_STA_H

#include <cstddef>
#include <cstdint>

#include "esp_err.h"

// Brings up airgradient-wifi (EspWifiHal + WifiManager, credentials in the
// "wifi_creds" NVS namespace) and auto-connects to the saved networks. When
// that list is empty, the station config already in esp_wifi's own NVS
// storage is copied into it first, once. NVS must be initialised already.
// Returns ESP_OK on got-IP, ESP_ERR_NOT_FOUND when no network is saved or
// importable, ESP_ERR_TIMEOUT when no IP arrives within timeout_ms (the
// manager keeps retrying), or ESP_FAIL when the driver cannot start.
esp_err_t wifi_sta_connect_stored(uint32_t timeout_ms);

// Waits up to timeout_ms for an IP. True once connected.
bool wifi_sta_wait_ip(uint32_t timeout_ms);

// True while the station has an IP.
bool wifi_sta_connected();

// Starts a new auto-connect attempt. WifiManager stops after a disconnect it
// does not retry (for example auth_failed), so the caller retries.
esp_err_t wifi_sta_reconnect();

// SSID of the access point while connected. False when not connected.
bool wifi_sta_ssid(char *out, size_t len);

#endif // ONE_GEN10_WIFI_STA_H
