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

// Hold: the middle pad kept touched for board::kPadHoldMs.
enum class Pad : uint8_t { Left, Middle, Right, Hold };

// Polls the CAP1133 / CAP1203 touch controller every board::kTouchPollMs and
// posts to the returned queue: left or right when touched, middle when a
// touch shorter than board::kPadHoldMs ends, Pad::Hold once when a middle
// touch reaches it. Returns nullptr if no controller answers.
QueueHandle_t touch_start(i2c_master_bus_handle_t bus);

#endif // ONE_GEN10_TOUCH_H
