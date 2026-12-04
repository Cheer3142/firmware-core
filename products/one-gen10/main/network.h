/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_NETWORK_H
#define ONE_GEN10_NETWORK_H

#include <cstdint>

// Connection state, from the network task.
enum class NetState : uint8_t {
  Starting,      // WiFi not up yet since start
  Offline,       // offline mode: WiFi and the cloud stay off
  NoWifi,        // WiFi lost or not set up
  CloudOff,      // WiFi up, cloud connection turned off
  Connecting,    // WiFi up, no server reply yet
  NotRegistered, // the server does not know this device (HTTP 400)
  ServerLost,    // the last config fetch or upload failed
  Ok,            // the last config fetch and upload succeeded
};

// Connection shown on the System page.
struct NetworkStatus {
  enum class Kind { None, Wifi, Cellular };
  Kind kind = Kind::None;
  bool connected = false;
  const char *name = ""; // WiFi SSID or cellular operator
  NetState state = NetState::Starting;
  int rssi = 0; // dBm, while connected
};

// Starts the network task. Offline: it only marks a freshly updated image
// valid and ends. Otherwise it joins WiFi with the saved credentials and keeps
// it up, starts the clock (SNTP), and while the cloud is on fetches the device
// config and uploads the latest readings every board::kCloudIntervalMs and
// checks for a firmware update every board::kOtaCheckIntervalMs.
// NVS must be initialised already.
void network_start(bool offline, bool cloud);

// Turns the cloud connection on or off; takes effect within a second.
void network_set_cloud(bool on);

// True once after WiFi setup changed the cloud setting (the portal's
// "disable cloud" choice); `on` is the new value for the caller to save.
bool network_take_cloud_change(bool &on);

// Current connection. Call from one task only (the SSID is kept in a static
// buffer).
NetworkStatus network_status();
// Current state only; safe from any task.
NetState network_state();

// Short text for a state the user should notice ("No WiFi", "Server lost",
// "Not registered"); nullptr for the others.
const char *network_problem(NetState state);

#endif // ONE_GEN10_NETWORK_H
