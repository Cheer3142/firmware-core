/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_TOUCH_H
#define ONE_GEN10_TOUCH_H

#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

// Hold: the middle pad kept touched for board::kPadHoldMs. The back button
// sends ButtonArmed once held board::kButtonArmMs, ButtonTick every second
// after that, then ButtonReset at board::kButtonResetMs, or ButtonCancel
// when released in between.
enum class Pad : uint8_t {
  Left,
  Middle,
  Right,
  Hold,
  ButtonArmed,
  ButtonTick,
  ButtonCancel,
  ButtonReset
};

// Polls the CAP1133 / CAP1203 touch controller every board::kTouchPollMs and
// posts to the returned queue: left or right when touched, middle when a
// touch shorter than board::kPadHoldMs ends, Pad::Hold once when a middle
// touch reaches it. Also polls the back button. Returns nullptr if the task
// could not start.
QueueHandle_t touch_start(i2c_master_bus_handle_t bus);

// Pad LEDs (CAP1133) go dark after `seconds` without a touch or button press
// and light again at the next one; 0 keeps them lit.
void touch_set_led_timeout(uint16_t seconds);

#endif // ONE_GEN10_TOUCH_H
