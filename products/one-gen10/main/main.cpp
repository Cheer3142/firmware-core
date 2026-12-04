/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "driver/i2c_master.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "board_config.h"
#include "ext_watchdog.h"
#include "frontlight.h"
#include "led_bar.h"
#include "network.h"
#include "sensors.h"
#include "settings.h"
#include "touch.h"
#include "ui.h"

static constexpr const char *TAG = "one_gen10";

namespace {

constexpr uint8_t kI2cGlitchIgnore = 7;

i2c_master_bus_handle_t open_i2c() {
  i2c_master_bus_config_t cfg = {};
  cfg.i2c_port = I2C_NUM_0;
  cfg.sda_io_num = static_cast<gpio_num_t>(board::kI2cSda);
  cfg.scl_io_num = static_cast<gpio_num_t>(board::kI2cScl);
  cfg.clk_source = I2C_CLK_SRC_DEFAULT;
  cfg.glitch_ignore_cnt = kI2cGlitchIgnore;
  cfg.flags.enable_internal_pullup = true;
  i2c_master_bus_handle_t bus = nullptr;
  if (i2c_new_master_bus(&cfg, &bus) != ESP_OK) {
    ESP_LOGE(TAG, "I2C bus init failed");
    return nullptr;
  }
  return bus;
}

} // namespace

extern "C" void app_main() {
  ext_watchdog_start();
  ESP_LOGI(TAG, "version=%s", esp_app_get_description()->version);
  // Called outside any log macro: an ESP_LOGI argument is not evaluated
  // when the build leaves INFO logs out.
  esp_err_t nvs = nvs_flash_init();
  if (nvs == ESP_ERR_NVS_NO_FREE_PAGES || nvs == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    nvs = nvs_flash_init();
  }
  if (nvs != ESP_OK) {
    ESP_LOGE(TAG, "NVS init failed: %s, settings not kept", esp_err_to_name(nvs));
  }
  frontlight_init();
  led_bar_init();

  i2c_master_bus_handle_t bus = open_i2c();
  QueueHandle_t pads = nullptr;
  if (bus != nullptr) {
    pads = touch_start(bus);
    sensors_start(bus);
  }
  ui_start(pads);
  const Settings settings = settings_load();
  network_start(settings.offline, settings.cloud);
}
