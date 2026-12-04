/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_BOARD_CONFIG_H
#define ONE_GEN10_BOARD_CONFIG_H

#include <cstdint>

namespace board {

// TPL5010 external watchdog: DONE pulse on GPIO15 every second.
inline constexpr int kExtWatchdogGpio = 15;
inline constexpr uint32_t kExtWatchdogFeedMs = 1000;

// Shared I2C bus: SHT40, SGP41, SPL07, SPS30, S12 and the touch controller.
inline constexpr int kI2cSda = 7;
inline constexpr int kI2cScl = 6;
inline constexpr int kI2cProbeTimeoutMs = 50;

// Senseair S88 (Modbus, 9600 8N1) on UART1, PMS5003 on UART0.
inline constexpr int kCo2Rx = 4;
inline constexpr int kCo2Tx = 5;
inline constexpr int kPmRx = 12;
inline constexpr int kPmTx = 11;
inline constexpr int kSensorBaud = 9600;
inline constexpr uint8_t kSps30Addr = 0x69;

// E-paper GDEY0213B74 (SSD1680) on SPI2.
inline constexpr int kEpdSclk = 0;
inline constexpr int kEpdMosi = 1;
inline constexpr int kEpdCs = 2;
inline constexpr int kEpdDc = 8;
inline constexpr int kEpdBusy = 9;
inline constexpr int kEpdRst = 10;
inline constexpr int kEpdSpiHz = 4000000;

// Frontlight PWM (LEDC), 10-bit at 5 kHz.
inline constexpr int kFrontlightGpio = 3;
inline constexpr uint32_t kFrontlightPwmHz = 5000;

// WS2812 LED bar data line (RMT), 11 LEDs.
inline constexpr int kLedBarGpio = 27;

// Capacitive touch controller (CAP1133 or CAP1203, both at 0x28).
// CS1 / CS2 / CS3 are the left, middle and right pads.
inline constexpr uint8_t kTouchAddr = 0x28;
inline constexpr uint32_t kTouchPollMs = 30;
inline constexpr uint32_t kPadHoldMs = 2000; // hold the middle pad: back to Home

// Sensor timing.
inline constexpr uint32_t kSensorPowerUpMs = 1000;
inline constexpr uint32_t kSgpSampleMs = 1000;
inline constexpr uint32_t kMeasureMs = 5000;

// WiFi and firmware updates.
inline constexpr uint32_t kWifiConnectTimeoutMs = 30000;
inline constexpr uint32_t kWifiReconnectMs = 30000; // new attempt while offline
inline constexpr const char *kOtaDomain = "hw.airgradient.com";
inline constexpr uint32_t kCloudIntervalMs = 60 * 1000; // config fetch and upload
// Start-up pages: wait for sensor detection, show a message, wait for readings.
inline constexpr uint32_t kBootSensorsMs = 10 * 1000;
inline constexpr uint32_t kBootMessageMs = 2000;
inline constexpr uint32_t kBootWarmUpMs = 60 * 1000;
inline constexpr uint32_t kOtaCheckIntervalMs = 60 * 60 * 1000; // once an hour
inline constexpr uint32_t kPortalTimeoutMs = 5 * 60 * 1000;      // WiFi setup hotspot
inline constexpr uint32_t kPortalJoinTimeoutMs = 20 * 1000;      // one join from the hotspot

// Clock for the plot time axis. The time zone is fixed until the device gets
// one from the dashboard or Settings (POSIX TZ string; "ICT-7" is UTC+7).
inline constexpr const char *kNtpServer = "pool.ntp.org";
inline constexpr const char *kTimezone = "ICT-7";

// Model number shown on the System page.
inline constexpr const char *kModel = "I-10PSL-DE";

} // namespace board

#endif // ONE_GEN10_BOARD_CONFIG_H
