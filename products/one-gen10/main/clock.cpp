/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "clock.h"

#include <cstdlib>
#include <ctime>

#include "esp_log.h"
#include "esp_netif_sntp.h"

#include "board_config.h"
#include "ui_model.h"

static constexpr const char *TAG = "clock";

namespace {

// Any time before this is the unset clock, not a synced one.
constexpr time_t kSyncedAfter = 1735689600; // 2025-01-01 00:00 UTC
bool s_started = false;
bool s_tz_set = false;

// The system time survives a software restart (offline mode restarts the
// monitor), so the time zone is set whether or not SNTP runs.
void set_timezone() {
  if (s_tz_set) {
    return;
  }
  s_tz_set = true;
  setenv("TZ", board::kTimezone, 1);
  tzset();
}

} // namespace

void clock_start() {
  if (s_started) {
    return;
  }
  s_started = true;
  set_timezone();
  esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(board::kNtpServer);
  cfg.sync_cb = [](struct timeval *) { ESP_LOGI(TAG, "time synced"); };
  esp_netif_sntp_init(&cfg);
}

bool clock_now_local(int64_t &local) {
  set_timezone();
  const time_t now = time(nullptr);
  if (now < kSyncedAfter) {
    return false;
  }
  struct tm lt = {};
  localtime_r(&now, &lt);
  local = static_cast<int64_t>(now) + ui_model::utc_offset_s(now, lt.tm_hour, lt.tm_min, lt.tm_sec);
  return true;
}
