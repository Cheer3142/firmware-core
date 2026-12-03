/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "wifi_station_service.h"

#include <utility>

#include "ag_log.h"

static constexpr const char *TAG = "WifiStation";

WifiStationService::WifiStationService(WifiManager &wifi) : WifiStationService(wifi, Config{}) {}

WifiStationService::WifiStationService(WifiManager &wifi, const Config &config)
    : _wifi(wifi), _config(config) {}

void WifiStationService::set_on_change(ChangeCallback cb) { _on_change = std::move(cb); }

WifiStatus WifiStationService::start(uint32_t now_ms) {
  _install_callbacks();
  _wifi.set_mode(WifiMode::Sta);
  _started = true;
  return _attempt(now_ms);
}

void WifiStationService::tick(uint32_t now_ms) {
  if (!_started.load() || _held.load() || _connected.load()) {
    return;
  }
  if (!_attempt_now && now_ms - _last_attempt_ms < _config.reconnect_interval_ms) {
    return;
  }
  _attempt(now_ms);
}

void WifiStationService::hold() {
  _held = true;
  AG_LOGI(TAG, "held");
}

void WifiStationService::release(uint32_t now_ms, bool connected) {
  _install_callbacks();
  _set_connected(connected);
  _attempt_now = !connected;
  _last_attempt_ms = now_ms;
  _held = false;
  AG_LOGI(TAG, "released, connected=%d", connected ? 1 : 0);
}

WifiStatusSnapshot WifiStationService::snapshot() const { return _wifi.status_snapshot(); }

void WifiStationService::_install_callbacks() {
  _wifi.set_on_got_ip([this](uint32_t) { _set_connected(true); });
  _wifi.set_on_disconnected([this](WifiDisconnectReason reason) {
    AG_LOGW(TAG, "disconnected reason=%d", static_cast<int>(reason));
    _set_connected(false);
  });
}

void WifiStationService::_set_connected(bool connected) {
  if (_connected.exchange(connected) == connected) {
    return;
  }
  if (_on_change) {
    _on_change(connected);
  }
}

WifiStatus WifiStationService::_attempt(uint32_t now_ms) {
  _last_attempt_ms = now_ms;
  _attempt_now = false;
  WifiStaConfig sta{}; // empty SSID: auto-connect from the saved networks
  const WifiStatus status = _wifi.connect(sta);
  if (status != WifiStatus::Ok) {
    AG_LOGW(TAG, "connect attempt: status=%d", static_cast<int>(status));
  }
  return status;
}
