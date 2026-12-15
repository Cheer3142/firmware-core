/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "epaper.h"

#include <cstring>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "board_config.h"

static constexpr const char *TAG = "epaper";

namespace epaper {
namespace {

// Controller RAM is 128 columns by 250 rows; columns 122..127 are off the glass.
constexpr int kRamWidth = 128;
constexpr int kRows = 250;
constexpr int kRowBytes = kRamWidth / 8;
constexpr size_t kFrameBytes = static_cast<size_t>(kRowBytes) * kRows;
constexpr int kTileCols = 32; // 256 px
constexpr int kTileRows = 16; // 128 px
constexpr int kCanvasRowBytes = kTileCols;
constexpr size_t kCanvasBytes = static_cast<size_t>(kCanvasRowBytes) * kTileRows * 8;
constexpr int64_t kFullEveryUs = 3 * 60 * 1000000LL; // since the last full refresh
constexpr uint32_t kBusyPollMs = 10;
constexpr uint32_t kBusyTimeoutMs = 10000;
constexpr uint32_t kResetPulseMs = 10;
// Border waveform (0x3C): follow the LUT for the paper colour of the theme,
// LUT1 (white) or LUT0 (black, inverted frame).
constexpr uint8_t kBorderWhite = 0x05;
constexpr uint8_t kBorderBlack = 0x04;

spi_device_handle_t s_spi = nullptr;
uint8_t *s_tx = nullptr; // DMA-capable frame in panel layout
uint8_t s_canvas[kCanvasBytes];
u8g2_t s_u8g2;
bool s_ok = false;
uint8_t s_border = kBorderWhite; // for the frame being sent
bool s_image_on_glass = false;
int64_t s_last_full_us = 0;

#define EPD_TRY(expr)                                                                              \
  do {                                                                                             \
    const esp_err_t e_ = (expr);                                                                   \
    if (e_ != ESP_OK) {                                                                            \
      ESP_LOGW(TAG, "step at line %d failed: %s, busy=%d", __LINE__, esp_err_to_name(e_),          \
               gpio_get_level(static_cast<gpio_num_t>(board::kEpdBusy)));                          \
      return e_;                                                                                   \
    }                                                                                              \
  } while (0)

gpio_num_t pin(int n) { return static_cast<gpio_num_t>(n); }

// At least one tick, so a short delay still yields.
void delay_ms(uint32_t ms) {
  const TickType_t ticks = pdMS_TO_TICKS(ms);
  vTaskDelay(ticks > 0 ? ticks : 1);
}

// BUSY is high while the controller works.
esp_err_t wait_busy_low() {
  const int64_t deadline_us = esp_timer_get_time() + static_cast<int64_t>(kBusyTimeoutMs) * 1000;
  while (gpio_get_level(pin(board::kEpdBusy)) != 0) {
    if (esp_timer_get_time() >= deadline_us) {
      return ESP_ERR_TIMEOUT;
    }
    delay_ms(kBusyPollMs);
  }
  return ESP_OK;
}

esp_err_t write(bool is_data, const uint8_t *bytes, size_t len) {
  gpio_set_level(pin(board::kEpdDc), is_data ? 1 : 0);
  gpio_set_level(pin(board::kEpdCs), 0);
  spi_transaction_t t = {};
  t.length = len * 8;
  if (bytes == s_tx) {
    t.tx_buffer = bytes;
  } else {
    t.flags = SPI_TRANS_USE_TXDATA;
    memcpy(t.tx_data, bytes, len);
  }
  const esp_err_t err = spi_device_polling_transmit(s_spi, &t);
  gpio_set_level(pin(board::kEpdCs), 1);
  return err;
}

esp_err_t cmd(uint8_t c) { return write(false, &c, 1); }

esp_err_t data(uint8_t d) { return write(true, &d, 1); }

esp_err_t hw_reset() {
  gpio_set_level(pin(board::kEpdRst), 0);
  delay_ms(kResetPulseMs);
  gpio_set_level(pin(board::kEpdRst), 1);
  delay_ms(kResetPulseMs);
  return wait_busy_low();
}

esp_err_t set_gate_and_entry() {
  EPD_TRY(cmd(0x01)); // driver output: 250 gate lines
  EPD_TRY(data((kRows - 1) % 256));
  EPD_TRY(data((kRows - 1) / 256));
  EPD_TRY(data(0x00));
  EPD_TRY(cmd(0x11)); // data entry: X increment, Y decrement
  return data(0x01);
}

esp_err_t set_window() {
  EPD_TRY(cmd(0x44));
  EPD_TRY(data(0x00));
  EPD_TRY(data(kRowBytes - 1));
  EPD_TRY(cmd(0x45));
  EPD_TRY(data((kRows - 1) % 256));
  EPD_TRY(data((kRows - 1) / 256));
  EPD_TRY(data(0x00));
  return data(0x00);
}

esp_err_t set_cursor() {
  EPD_TRY(cmd(0x4E));
  EPD_TRY(data(0x00));
  EPD_TRY(cmd(0x4F));
  EPD_TRY(data((kRows - 1) % 256));
  return data((kRows - 1) / 256);
}

// New (0x24) and old (0x26) planes both get the frame, so the next partial
// refresh differences against the image on the glass.
esp_err_t write_both_planes() {
  EPD_TRY(set_cursor());
  EPD_TRY(cmd(0x24));
  EPD_TRY(write(true, s_tx, kFrameBytes));
  EPD_TRY(set_cursor());
  EPD_TRY(cmd(0x26));
  return write(true, s_tx, kFrameBytes);
}

esp_err_t activate(uint8_t sequence) {
  EPD_TRY(cmd(0x22));
  EPD_TRY(data(sequence));
  EPD_TRY(cmd(0x20));
  return wait_busy_low();
}

esp_err_t refresh_full() {
  EPD_TRY(hw_reset());
  EPD_TRY(cmd(0x12)); // software reset
  EPD_TRY(wait_busy_low());
  EPD_TRY(set_gate_and_entry());
  EPD_TRY(set_window());
  EPD_TRY(cmd(0x3C)); // border waveform
  EPD_TRY(data(s_border));
  EPD_TRY(cmd(0x21));
  EPD_TRY(data(0x00));
  EPD_TRY(data(0x80));
  EPD_TRY(cmd(0x18)); // internal temperature sensor
  EPD_TRY(data(0x80));
  EPD_TRY(write_both_planes());
  return activate(0xF7);
}

// The temperature register is forced to 100 C so the controller loads its
// shortest OTP waveform; 0xC7 then drives every pixel once.
esp_err_t refresh_fast() {
  EPD_TRY(hw_reset());
  EPD_TRY(cmd(0x12));
  EPD_TRY(wait_busy_low());
  EPD_TRY(cmd(0x18));
  EPD_TRY(data(0x80));
  EPD_TRY(activate(0xB1));
  EPD_TRY(cmd(0x1A));
  EPD_TRY(data(0x64));
  EPD_TRY(data(0x00));
  EPD_TRY(activate(0x91));
  EPD_TRY(set_gate_and_entry());
  EPD_TRY(set_window());
  EPD_TRY(cmd(0x3C));
  EPD_TRY(data(s_border));
  EPD_TRY(write_both_planes());
  return activate(0xC7);
}

// Hardware reset only, so both RAM planes keep the last image; only the new
// plane is written and the controller drives the pixels that differ.
esp_err_t refresh_partial() {
  EPD_TRY(hw_reset());
  EPD_TRY(set_gate_and_entry());
  EPD_TRY(cmd(0x3C));
  EPD_TRY(data(0x80));
  EPD_TRY(set_window());
  EPD_TRY(set_cursor());
  EPD_TRY(cmd(0x24));
  EPD_TRY(write(true, s_tx, kFrameBytes));
  return activate(0xFF);
}

// u8g2 renders the landscape canvas row-major, leftmost pixel in bit 7,
// 1 = ink. Canvas (x, y) goes to RAM column y, row x. The panel takes the
// leftmost RAM column in bit 7, 1 = white.
void canvas_to_frame(bool inverted) {
  memset(s_tx, 0xFF, kFrameBytes);
  for (int y = 0; y < kHeight; ++y) {
    const uint8_t *row = s_canvas + static_cast<size_t>(y) * kCanvasRowBytes;
    for (int x = 0; x < kWidth; ++x) {
      const bool ink = (row[x / 8] & (0x80u >> (x % 8))) != 0;
      if (ink != inverted) {
        s_tx[x * kRowBytes + y / 8] &= static_cast<uint8_t>(~(0x80u >> (y % 8)));
      }
    }
  }
}

const u8x8_display_info_t kDisplayInfo = {
    /* chip_enable_level = */ 0,
    /* chip_disable_level = */ 1,
    /* post_chip_enable_wait_ns = */ 0,
    /* pre_chip_disable_wait_ns = */ 0,
    /* reset_pulse_width_ms = */ 0,
    /* post_reset_wait_ms = */ 0,
    /* sda_setup_time_ns = */ 0,
    /* sck_pulse_width_ns = */ 0,
    /* sck_clock_hz = */ static_cast<uint32_t>(board::kEpdSpiHz),
    /* spi_mode = */ 0,
    /* i2c_bus_clock_100kHz = */ 0,
    /* data_setup_time_ns = */ 0,
    /* write_pulse_width_ns = */ 0,
    /* tile_width = */ kTileCols,
    /* tile_hight = */ kTileRows,
    /* default_x_offset = */ 0,
    /* flipmode_x_offset = */ 0,
    /* pixel_width = */ kWidth,
    /* pixel_height = */ kHeight,
};

uint8_t display_cb(u8x8_t *u8x8, uint8_t msg, uint8_t, void *) {
  if (msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) {
    u8x8_d_helper_display_setup_memory(u8x8, &kDisplayInfo);
  }
  return 1;
}

const char *name(Refresh mode) {
  switch (mode) {
  case Refresh::Full:
    return "full";
  case Refresh::Fast:
    return "fast";
  default:
    return "partial";
  }
}

} // namespace

bool init() {
  gpio_config_t out = {};
  out.pin_bit_mask = (1ULL << board::kEpdCs) | (1ULL << board::kEpdDc) | (1ULL << board::kEpdRst);
  out.mode = GPIO_MODE_OUTPUT;
  gpio_config_t in = {};
  in.pin_bit_mask = 1ULL << board::kEpdBusy;
  in.mode = GPIO_MODE_INPUT;
  if (gpio_config(&out) != ESP_OK || gpio_config(&in) != ESP_OK) {
    return false;
  }
  gpio_set_level(pin(board::kEpdCs), 1);
  gpio_set_level(pin(board::kEpdDc), 1);
  gpio_set_level(pin(board::kEpdRst), 1);

  spi_bus_config_t bus = {};
  bus.sclk_io_num = board::kEpdSclk;
  bus.mosi_io_num = board::kEpdMosi;
  bus.miso_io_num = -1;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = static_cast<int>(kFrameBytes);
  spi_device_interface_config_t dev = {};
  dev.mode = 0;
  dev.clock_speed_hz = board::kEpdSpiHz;
  dev.spics_io_num = -1; // CS is driven here so a command and its data stay selected
  dev.queue_size = 1;
  dev.flags = SPI_DEVICE_NO_DUMMY;
  s_tx = static_cast<uint8_t *>(heap_caps_malloc(kFrameBytes, MALLOC_CAP_DMA));
  if (s_tx == nullptr || spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK ||
      spi_bus_add_device(SPI2_HOST, &dev, &s_spi) != ESP_OK) {
    ESP_LOGE(TAG, "SPI init failed");
    return false;
  }

  u8g2_SetupDisplay(&s_u8g2, display_cb, u8x8_dummy_cb, u8x8_dummy_cb, u8x8_dummy_cb);
  u8g2_SetupBuffer(&s_u8g2, s_canvas, kTileRows, u8g2_ll_hvline_horizontal_right_lsb, U8G2_R0);
  u8g2_SetFontMode(&s_u8g2, 1);
  u8g2_ClearBuffer(&s_u8g2);
  if (hw_reset() != ESP_OK) {
    ESP_LOGE(TAG, "panel not responding (BUSY stays high)");
    return false;
  }
  s_ok = true;
  ESP_LOGI(TAG, "panel ready, busy=%d", gpio_get_level(pin(board::kEpdBusy)));
  return true;
}

u8g2_t *canvas() { return &s_u8g2; }

bool show(Refresh mode, bool inverted) {
  if (!s_ok) {
    return false;
  }
  if (mode != Refresh::Full &&
      (!s_image_on_glass || esp_timer_get_time() - s_last_full_us >= kFullEveryUs)) {
    mode = Refresh::Full;
  }
  canvas_to_frame(inverted);
  s_border = inverted ? kBorderBlack : kBorderWhite;
  const int64_t start_us = esp_timer_get_time();
  esp_err_t err = ESP_OK;
  switch (mode) {
  case Refresh::Full:
    err = refresh_full();
    break;
  case Refresh::Fast:
    err = refresh_fast();
    break;
  case Refresh::Partial:
    err = refresh_partial();
    break;
  }
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "%s refresh failed: %s", name(mode), esp_err_to_name(err));
    s_image_on_glass = false;
    return false;
  }
  s_image_on_glass = true;
  if (mode == Refresh::Full) {
    s_last_full_us = start_us;
  }
  ESP_LOGI(TAG, "%s refresh %ld ms", name(mode),
           static_cast<long>((esp_timer_get_time() - start_us) / 1000));
  return true;
}

} // namespace epaper
