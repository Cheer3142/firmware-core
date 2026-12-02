/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "network.h"

#include "wifi_sta.h"

NetworkStatus network_status() {
  static char ssid[33];
  NetworkStatus s;
  s.kind = NetworkStatus::Kind::Wifi;
  s.connected = wifi_sta_ssid(ssid, sizeof(ssid));
  s.name = s.connected ? ssid : "";
  return s;
}
