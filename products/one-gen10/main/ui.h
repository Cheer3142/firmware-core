/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_UI_H
#define ONE_GEN10_UI_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

// Starts the UI task: draws Home and Settings on the e-paper, reacts to pad
// presses from `pads` (may be nullptr when no touch controller was found) and
// repaints Home with new readings at the chosen refresh rate.
void ui_start(QueueHandle_t pads);

#endif // ONE_GEN10_UI_H
