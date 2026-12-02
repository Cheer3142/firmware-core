/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_NETWORK_H
#define ONE_GEN10_NETWORK_H

// Connection shown on the System page.
struct NetworkStatus {
  enum class Kind { None, Wifi, Cellular };
  Kind kind = Kind::None;
  bool connected = false;
  const char *name = ""; // WiFi SSID or cellular operator
};

// Current WiFi connection; kind is Wifi once a station network is saved.
NetworkStatus network_status();

#endif // ONE_GEN10_NETWORK_H
