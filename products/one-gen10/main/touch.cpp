/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "touch.h"

#include <initializer_list>

#include "esp_log.h"
#include "freertos/task.h"

#include "board_config.h"

static constexpr const char *TAG = "touch";

namespace {

// Register map shared by CAP1133 and CAP1203.
constexpr uint8_t kRegMainControl = 0x00;
constexpr uint8_t kRegInputStatus = 0x03;
constexpr uint8_t kRegSensitivity = 0x1F;
constexpr uint8_t kRegSensorEnable = 0x21;
constexpr uint8_t kRegAvgSampling = 0x24;
constexpr uint8_t kRegCalibrate = 0x26;
constexpr uint8_t kRegInterruptEnable = 0x27;
constexpr uint8_t kRegRepeatEnable = 0x28;
constexpr uint8_t kRegMultipleTouch = 0x2A;
constexpr uint8_t kRegProductId = 0xFD;

// CAP1133 only: one LED driver per pad.
constexpr uint8_t kRegLedLinking = 0x72;    // LED follows its pad's touch state
constexpr uint8_t kRegLedPolarity = 0x73;   // non-inverted: lit at rest, dark when touched
constexpr uint8_t kRegLedDirectDuty = 0x93; // max / min duty of a linked LED
constexpr uint8_t kLedDutyFull = 0xF0;      // fully on and fully off

constexpr uint8_t kMainControlInt = 0x01;
constexpr uint8_t kMainControlGainMask = 0xC0;
constexpr uint8_t kGain2x = 0x40;              // GAIN[1:0] = 01b
constexpr uint8_t kDeltaSenseMask = 0x70;      // DELTA_SENSE[2:0], bits 6:4
constexpr uint8_t kDeltaSense128x = 0x00;      // most sensitive
constexpr uint8_t kAvg8Samp1280us35ms = 0x38;  // 8 samples, 1.28 ms, 35 ms cycle
constexpr uint8_t kMultipleTouchSingle = 0x80; // one pad at a time
constexpr uint8_t kPadMask = 0x07;             // CS1..CS3
constexpr uint8_t kProductCap1133 = 0x54;
constexpr uint8_t kProductCap1203 = 0x6D;

constexpr int kI2cTimeoutMs = 20;
constexpr uint32_t kI2cHz = 100000;
constexpr int kQueueLength = 8;
constexpr uint32_t kTaskStack = 3072;

i2c_master_dev_handle_t s_dev = nullptr;
QueueHandle_t s_queue = nullptr;

bool read_reg(uint8_t reg, uint8_t &value) {
  return i2c_master_transmit_receive(s_dev, &reg, 1, &value, 1, kI2cTimeoutMs) == ESP_OK;
}

bool write_reg(uint8_t reg, uint8_t value) {
  const uint8_t buf[2] = {reg, value};
  return i2c_master_transmit(s_dev, buf, sizeof(buf), kI2cTimeoutMs) == ESP_OK;
}

// Every setting is written, reset value or not: a soft reboot does not reset
// the part. Ends with a recalibration at the new gain (up to 600 ms; a finger
// on a pad meanwhile spoils that pad's base count).
bool configure() {
  uint8_t sens = 0;
  uint8_t main = 0;
  bool ok =
      write_reg(kRegSensorEnable, kPadMask) && write_reg(kRegMultipleTouch, kMultipleTouchSingle) &&
      write_reg(kRegAvgSampling, kAvg8Samp1280us35ms) && write_reg(kRegInterruptEnable, kPadMask) &&
      write_reg(kRegRepeatEnable, 0x00) && read_reg(kRegSensitivity, sens) &&
      write_reg(kRegSensitivity,
                static_cast<uint8_t>((sens & ~kDeltaSenseMask) | kDeltaSense128x)) &&
      read_reg(kRegMainControl, main);
  if (ok) {
    main = static_cast<uint8_t>((main & ~(kMainControlGainMask | kMainControlInt)) | kGain2x);
    ok = write_reg(kRegMainControl, main) && write_reg(kRegCalibrate, kPadMask);
  }
  return ok;
}

// Pad LEDs (CAP1133): each LED is linked to its pad, lit while the pad is idle
// and dark under a finger, at full brightness.
bool configure_leds() {
  return write_reg(kRegLedLinking, kPadMask) && write_reg(kRegLedPolarity, kPadMask) &&
         write_reg(kRegLedDirectDuty, kLedDutyFull);
}

// The input status bits latch until INT is cleared; a pad still touched sets
// its bit again on the next sample.
uint8_t read_pads() {
  uint8_t status = 0;
  if (!read_reg(kRegInputStatus, status)) {
    return 0;
  }
  uint8_t main = 0;
  if (read_reg(kRegMainControl, main) && (main & kMainControlInt)) {
    write_reg(kRegMainControl, static_cast<uint8_t>(main & ~kMainControlInt));
  }
  return status & kPadMask;
}

// Left and right are sent when touched. The middle pad is sent when the
// finger lifts within board::kPadHoldMs; held that long it sends Pad::Hold
// once instead, at that moment.
void touch_task(void *) {
  constexpr int kMiddle = static_cast<int>(Pad::Middle);
  uint8_t previous = 0;
  uint32_t middle_ms = 0;
  bool hold_sent = false;
  while (true) {
    const uint8_t pads = read_pads();
    const uint8_t pressed = pads & static_cast<uint8_t>(~previous);
    previous = pads;
    for (Pad pad : {Pad::Left, Pad::Right}) {
      if (pressed & (1u << static_cast<int>(pad))) {
        xQueueSend(s_queue, &pad, 0);
      }
    }
    if (pads & (1u << kMiddle)) {
      middle_ms += board::kTouchPollMs;
      if (!hold_sent && middle_ms >= board::kPadHoldMs) {
        hold_sent = true;
        const Pad pad = Pad::Hold;
        xQueueSend(s_queue, &pad, 0);
      }
    } else {
      if (middle_ms > 0 && !hold_sent) {
        const Pad pad = Pad::Middle;
        xQueueSend(s_queue, &pad, 0);
      }
      middle_ms = 0;
      hold_sent = false;
    }
    vTaskDelay(pdMS_TO_TICKS(board::kTouchPollMs));
  }
}

} // namespace

QueueHandle_t touch_start(i2c_master_bus_handle_t bus) {
  i2c_device_config_t cfg = {};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.device_address = board::kTouchAddr;
  cfg.scl_speed_hz = kI2cHz;
  if (i2c_master_bus_add_device(bus, &cfg, &s_dev) != ESP_OK) {
    ESP_LOGE(TAG, "add device failed");
    return nullptr;
  }
  uint8_t product = 0;
  if (!read_reg(kRegProductId, product)) {
    ESP_LOGE(TAG, "no touch controller at 0x%02x", board::kTouchAddr);
    i2c_master_bus_rm_device(s_dev);
    s_dev = nullptr;
    return nullptr;
  }
  const char *name = product == kProductCap1133   ? "CAP1133"
                     : product == kProductCap1203 ? "CAP1203"
                                                  : "unknown";
  const bool configured = configure();
  const bool leds = product == kProductCap1133 && configure_leds();
  ESP_LOGI(TAG, "controller %s (product id 0x%02x), configured=%d, pad leds=%d", name, product,
           configured, leds);
  s_queue = xQueueCreate(kQueueLength, sizeof(Pad));
  xTaskCreate(touch_task, "touch", kTaskStack, nullptr, 6, nullptr);
  return s_queue;
}
