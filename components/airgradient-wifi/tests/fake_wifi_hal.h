/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef AG_WIFI_FAKE_WIFI_HAL_H
#define AG_WIFI_FAKE_WIFI_HAL_H

#include <functional>
#include <string>
#include <utility>

#include "../hal/wifi_hal.h"

// Records HAL calls and keeps the callbacks WifiManager installs, so a test
// can fire driver events by hand.
class FakeWifiHal : public WifiHal {
public:
  // -- Lifecycle --
  WifiStatus init() override { return WifiStatus::Ok; }
  void deinit() override {}

  WifiStatus set_mode(WifiMode mode) override {
    set_mode_calls += 1;
    last_mode_set = mode;
    _mode = mode;
    return WifiStatus::Ok;
  }
  WifiMode get_mode() const override { return _mode; }

  WifiStatus connect_sta(const char *ssid, const char *password) override {
    connect_calls += 1;
    last_ssid = ssid != nullptr ? ssid : "";
    last_password = password != nullptr ? password : "";
    return connect_status;
  }
  WifiStatus disconnect_sta() override {
    disconnect_calls += 1;
    return WifiStatus::Ok;
  }

  WifiStatus set_static_ip(const WifiStaticIpConfig &) override {
    set_static_ip_calls += 1;
    return WifiStatus::Ok;
  }
  WifiStatus clear_static_ip() override {
    clear_static_ip_calls += 1;
    return WifiStatus::Ok;
  }

  WifiStatus start_scan(const WifiScanConfig &) override {
    scan_calls += 1;
    return scan_status;
  }

  WifiStatus start_ap(const WifiApConfig &) override {
    start_ap_calls += 1;
    return WifiStatus::Ok;
  }
  WifiStatus stop_ap() override { return WifiStatus::Ok; }

  WifiStatusSnapshot get_status() const override {
    WifiStatusSnapshot snap;
    snap.mode = _mode;
    return snap;
  }

  WifiStatus set_power_save(WifiPowerSave) override { return WifiStatus::Ok; }

  WifiStatus start_mdns(const WifiMdnsConfig &cfg) override {
    start_mdns_calls += 1;
    last_mdns_hostname = (cfg.hostname != nullptr) ? cfg.hostname : "";
    last_mdns_service_type = (cfg.service_count > 0 && cfg.services != nullptr &&
                              cfg.services[0].service_type != nullptr)
                                 ? cfg.services[0].service_type
                                 : "";
    return start_mdns_status;
  }
  WifiStatus stop_mdns() override {
    stop_mdns_calls += 1;
    return stop_mdns_status;
  }

  WifiStatus arm_dhcp_timeout(uint32_t timeout_ms) override {
    dhcp_armed_calls += 1;
    last_dhcp_timeout_ms = timeout_ms;
    return WifiStatus::Ok;
  }
  WifiStatus cancel_dhcp_timeout() override {
    dhcp_cancel_calls += 1;
    return WifiStatus::Ok;
  }
  WifiStatus arm_retry_timer(uint32_t delay_ms) override {
    retry_armed_calls += 1;
    last_retry_delay_ms = delay_ms;
    return WifiStatus::Ok;
  }
  WifiStatus cancel_retry_timer() override {
    retry_cancel_calls += 1;
    return WifiStatus::Ok;
  }

  void set_on_sta_connected(WifiConnectedCallback cb) override { sta_connected_cb = std::move(cb); }
  void set_on_sta_disconnected(std::function<void(int)> cb) override {
    sta_disconnected_cb = std::move(cb);
  }
  void set_on_got_ip(WifiGotIpCallback cb) override { got_ip_cb = std::move(cb); }
  void set_on_scan_complete(WifiScanCompleteCallback cb) override {
    scan_complete_cb = std::move(cb);
  }
  void set_on_ap_client_joined(WifiApClientJoinedCallback cb) override {
    ap_join_cb = std::move(cb);
  }
  void set_on_ap_client_left(WifiApClientLeftCallback cb) override { ap_leave_cb = std::move(cb); }
  void set_on_dhcp_timeout(std::function<void()> cb) override { dhcp_timeout_cb = std::move(cb); }
  void set_on_retry_due(std::function<void()> cb) override { retry_due_cb = std::move(cb); }

  // Counters
  int set_mode_calls = 0;
  int connect_calls = 0;
  int disconnect_calls = 0;
  int set_static_ip_calls = 0;
  int clear_static_ip_calls = 0;
  int scan_calls = 0;
  int start_ap_calls = 0;
  int start_mdns_calls = 0;
  int stop_mdns_calls = 0;
  int dhcp_armed_calls = 0;
  int dhcp_cancel_calls = 0;
  int retry_armed_calls = 0;
  int retry_cancel_calls = 0;

  WifiStatus connect_status = WifiStatus::Ok;
  WifiStatus scan_status = WifiStatus::Ok;
  WifiStatus start_mdns_status = WifiStatus::Ok;
  WifiStatus stop_mdns_status = WifiStatus::Ok;
  WifiMode last_mode_set = WifiMode::Off;
  std::string last_ssid;
  std::string last_password;
  std::string last_mdns_hostname;
  std::string last_mdns_service_type;
  uint32_t last_dhcp_timeout_ms = 0;
  uint32_t last_retry_delay_ms = 0;

  // Captured callbacks (so tests can drive events)
  WifiConnectedCallback sta_connected_cb;
  std::function<void(int)> sta_disconnected_cb;
  WifiGotIpCallback got_ip_cb;
  WifiScanCompleteCallback scan_complete_cb;
  WifiApClientJoinedCallback ap_join_cb;
  WifiApClientLeftCallback ap_leave_cb;
  std::function<void()> dhcp_timeout_cb;
  std::function<void()> retry_due_cb;

private:
  WifiMode _mode = WifiMode::Off;
};

#endif // AG_WIFI_FAKE_WIFI_HAL_H
