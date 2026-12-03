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

// WiFi setup hotspot (captive portal from airgradient-provisioning, WiFi
// only, no BLE). A phone joins the open network wifi_portal_name() and picks
// the home network on http://192.168.4.1; the network is saved and joined.
// The hotspot closes by itself after board::kPortalTimeoutMs.
enum class PortalState : uint8_t {
  Off,        // never opened, or WiFi not started yet
  Open,       // hotspot up, waiting for a phone
  Connecting, // network received, joining it
  Connected,  // joined and saved
  Failed,     // could not join; hotspot still up
  Closed,     // closed by timeout
};

// Opens the hotspot. False when WiFi has not started or it is already open.
bool wifi_portal_open();
// Closes the hotspot (also after Connected: it stays up until closed);
// nothing happens when it is not open.
void wifi_portal_close();
PortalState wifi_portal_state();
// Call about once a second from a product task: cancels a join that has not
// got an IP within board::kPortalJoinTimeoutMs, so the page shows Failed and
// the phone can pick a network again; after the hotspot closes, reconnects
// the station if closing it dropped the connection.
void wifi_portal_poll();
// Hotspot name, "airgradient-<serial>".
const char *wifi_portal_name();

#endif // ONE_GEN10_WIFI_STA_H
