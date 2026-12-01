/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_EXT_WATCHDOG_H
#define ONE_GEN10_EXT_WATCHDOG_H

// Feeds the TPL5010 external watchdog once now, then from a task every
// board::kExtWatchdogFeedMs.
void ext_watchdog_start();

#endif // ONE_GEN10_EXT_WATCHDOG_H
