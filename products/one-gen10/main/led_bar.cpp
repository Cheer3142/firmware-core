/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "led_bar.h"

#include <cstring>

#include "driver/rmt_tx.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

#include "board_config.h"

static constexpr const char *TAG = "led_bar";

namespace {

// 100 ns per tick. WS2812B bit 0: 0.4 us high, 0.8 us low; bit 1: 0.8 us high,
// 0.4 us low; both within the part's +/-150 ns.
constexpr uint32_t kResolutionHz = 10 * 1000 * 1000;
constexpr uint16_t kT0H = 4;
constexpr uint16_t kT0L = 8;
constexpr uint16_t kT1H = 8;
constexpr uint16_t kT1L = 4;
constexpr size_t kMemSymbols = 48;
constexpr uint32_t kLatchUs = 300; // the -V5 revision latches after 280 us
constexpr uint32_t kTxTimeoutMs = 100;
constexpr int kBytesPerLed = 3;
constexpr int kFrameBytes = ui_model::kLedCount * kBytesPerLed;

rmt_channel_handle_t s_chan = nullptr;
rmt_encoder_handle_t s_encoder = nullptr;
uint8_t s_frame[kFrameBytes];  // wire order green, red, blue, scaled
uint8_t s_shown[kFrameBytes];  // last frame sent
bool s_have_shown = false;

bool transmit() {
  rmt_transmit_config_t tx = {};
  tx.loop_count = 0;
  tx.flags.eot_level = 0; // line parked low starts the latch interval
  if (rmt_transmit(s_chan, s_encoder, s_frame, sizeof(s_frame), &tx) != ESP_OK ||
      rmt_tx_wait_all_done(s_chan, kTxTimeoutMs) != ESP_OK) {
    ESP_LOGW(TAG, "transmit failed");
    return false;
  }
  esp_rom_delay_us(kLatchUs);
  return true;
}

} // namespace

bool led_bar_init() {
  rmt_tx_channel_config_t chan = {};
  chan.gpio_num = static_cast<gpio_num_t>(board::kLedBarGpio);
  chan.clk_src = RMT_CLK_SRC_DEFAULT;
  chan.resolution_hz = kResolutionHz;
  chan.mem_block_symbols = kMemSymbols;
  chan.trans_queue_depth = 2;
  if (rmt_new_tx_channel(&chan, &s_chan) != ESP_OK) {
    ESP_LOGE(TAG, "RMT channel not available");
    s_chan = nullptr;
    return false;
  }
  rmt_bytes_encoder_config_t enc = {};
  enc.bit0.level0 = 1;
  enc.bit0.duration0 = kT0H;
  enc.bit0.level1 = 0;
  enc.bit0.duration1 = kT0L;
  enc.bit1.level0 = 1;
  enc.bit1.duration0 = kT1H;
  enc.bit1.level1 = 0;
  enc.bit1.duration1 = kT1L;
  enc.flags.msb_first = 1;
  if (rmt_new_bytes_encoder(&enc, &s_encoder) != ESP_OK || rmt_enable(s_chan) != ESP_OK) {
    ESP_LOGE(TAG, "RMT encoder or enable failed");
    rmt_del_channel(s_chan);
    s_chan = nullptr;
    return false;
  }
  std::memset(s_frame, 0, sizeof(s_frame));
  transmit();
  ESP_LOGI(TAG, "%d LEDs on GPIO %d", ui_model::kLedCount, board::kLedBarGpio);
  return true;
}

void led_bar_show(const ui_model::Rgb colours[ui_model::kLedCount], uint8_t brightness) {
  if (s_chan == nullptr) {
    return;
  }
  for (int i = 0; i < ui_model::kLedCount; ++i) {
    uint8_t *px = &s_frame[i * kBytesPerLed];
    px[0] = static_cast<uint8_t>(colours[i].g * brightness / 255);
    px[1] = static_cast<uint8_t>(colours[i].r * brightness / 255);
    px[2] = static_cast<uint8_t>(colours[i].b * brightness / 255);
  }
  if (s_have_shown && std::memcmp(s_frame, s_shown, sizeof(s_frame)) == 0) {
    return;
  }
  if (transmit()) {
    std::memcpy(s_shown, s_frame, sizeof(s_frame));
    s_have_shown = true;
  }
}
