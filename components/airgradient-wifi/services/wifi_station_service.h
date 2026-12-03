/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef AG_WIFI_STATION_SERVICE_H
#define AG_WIFI_STATION_SERVICE_H

#include <atomic>
#include <cstdint>
#include <functional>

#include "../types/wifi_types.h"
#include "wifi_manager.h"

/// Keeps the station on the saved networks for as long as the product runs.
///
/// Owns: the station callbacks on WifiManager, the connected flag, and a new
/// auto-connect attempt every `reconnect_interval_ms` while disconnected
/// (WifiManager gives up after its own retries and after reasons it does not
/// retry, such as a wrong password). Another owner of the radio, for example
/// WiFi setup, can hold the service: no attempts are made until it releases.
///
/// Does not own: saving networks, WiFi setup, the cloud connection.
///
/// Time comes from the caller (`now_ms`, any monotonic millisecond clock that
/// may wrap), so the service has no task or timer of its own: call tick()
/// about once a second from a product task. Callbacks from WifiManager arrive
/// on the WiFi event task; connected(), held() and snapshot() are safe to call
/// from any task.
class WifiStationService {
public:
  struct Config {
    uint32_t reconnect_interval_ms = 30'000;
  };

  /// Called with true on got-IP and false when the connection is lost.
  using ChangeCallback = std::function<void(bool connected)>;

  explicit WifiStationService(WifiManager &wifi);
  WifiStationService(WifiManager &wifi, const Config &config);

  WifiStationService(const WifiStationService &) = delete;
  WifiStationService &operator=(const WifiStationService &) = delete;

  /// Set before start().
  void set_on_change(ChangeCallback cb);

  /// Switches WifiManager to station mode, installs the station callbacks and
  /// starts auto-connect to the saved networks. NotFound when none is saved;
  /// tick() keeps trying either way, so a network saved later is joined.
  WifiStatus start(uint32_t now_ms);

  /// Starts a new auto-connect attempt when started, not held, not connected
  /// and `reconnect_interval_ms` has passed since the last attempt.
  void tick(uint32_t now_ms);

  /// Stops reconnect attempts while another owner uses the radio.
  void hold();

  /// Ends a hold. The other owner may have replaced the station callbacks and
  /// joined or dropped a network without telling the service, so the
  /// callbacks are installed again and the caller states whether the station
  /// is associated with an IP now (`connected`). When it is not, the next
  /// tick() tries at once.
  void release(uint32_t now_ms, bool connected);

  bool started() const { return _started.load(); }
  bool held() const { return _held.load(); }
  bool connected() const { return _connected.load(); }

  /// WifiManager's snapshot: SSID, RSSI, channel and IP while connected.
  WifiStatusSnapshot snapshot() const;

private:
  void _install_callbacks();
  void _set_connected(bool connected);
  WifiStatus _attempt(uint32_t now_ms);

  WifiManager &_wifi;
  Config _config;
  ChangeCallback _on_change;
  std::atomic<bool> _started{false};
  std::atomic<bool> _held{false};
  std::atomic<bool> _connected{false};
  uint32_t _last_attempt_ms = 0;
  bool _attempt_now = false;
};

#endif // AG_WIFI_STATION_SERVICE_H
