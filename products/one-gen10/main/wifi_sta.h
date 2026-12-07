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
// "wifi_creds" NVS namespace, WifiStationService keeping the station up) and
// auto-connects to the saved networks. When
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

// Call about once a second: while disconnected, starts a new auto-connect
// attempt every board::kWifiReconnectMs (none while WiFi setup is open).
void wifi_sta_tick();

// Signal of the access point in dBm while connected, else 0.
int wifi_sta_rssi();

// SSID of the access point while connected. False when not connected.
bool wifi_sta_ssid(char *out, size_t len);

// WiFi setup from airgradient-provisioning, one way at a time: BLE for the
// AirGradient app, or a hotspot with a captive portal (a phone joins the open
// network wifi_portal_name() and picks the home network on
// http://192.168.4.1). The network is saved and joined.
enum class SetupMode : uint8_t { App, Hotspot };
// The hotspot closes by itself after board::kPortalTimeoutMs.
enum class PortalState : uint8_t {
  Off,        // never opened, or WiFi not started yet
  Open,       // hotspot up, waiting for a phone
  Connecting, // network received, joining it
  Connected,  // joined and saved
  Failed,     // could not join; hotspot still up
  Closed,     // closed by timeout
};

// Opens WiFi setup. False when WiFi has not started or setup is already open.
bool wifi_portal_open(SetupMode mode);
// Closes setup when open and opens it again the other way once it has
// stopped (wifi_portal_poll()); opens it when closed.
void wifi_portal_switch(SetupMode mode);
// The way setup is open, or was last opened.
SetupMode wifi_portal_mode();
// Closes the hotspot (also after Connected: it stays up until closed);
// nothing happens when it is not open.
void wifi_portal_close();
PortalState wifi_portal_state();
// True from wifi_portal_open() until setup is torn down, and while it is
// switching to the other way.
bool wifi_portal_is_open();
// True while setup is closing to open the other way.
bool wifi_portal_switching();
// Call about once a second from a product task: cancels a join that has not
// got an IP within board::kPortalJoinTimeoutMs, so the page shows Failed and
// the phone can pick a network again; after the hotspot closes, reconnects
// the station if closing it dropped the connection.
void wifi_portal_poll();
// Hotspot name, "airgradient-<serial>".
const char *wifi_portal_name();

// True once after a network was joined from WiFi setup; disable_cloud is
// the client's choice to keep the AirGradient server off.
bool wifi_portal_take_joined(bool &disable_cloud);

// Sends an application status code (ProvisioningBleStatus) to the BLE
// client while WiFi setup is open; nothing happens otherwise.
void wifi_portal_send_ble_status(uint8_t code);

// Factory reset: erases the saved networks (airgradient-wifi) and the station
// config esp_wifi keeps in its own NVS storage, so none is imported again.
void wifi_forget_all();

#endif // ONE_GEN10_WIFI_STA_H
