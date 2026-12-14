# Display and UI

The Gen 10 display shows eight Home views of the latest published averages
and their history. Left and right step through them in this order and wrap
around.

- **Summary.** CO₂ and PM2.5 side by side, then temperature, humidity,
  pressure, and the VOC and NOx indices in a strip of five cells.
- **CO₂ and PM2.5 glance.** One reading in large digits, with its air
  quality level in a band at the bottom: the CO₂ category, or the US AQI
  category of PM2.5, from the shared air quality functions.
  "Unhealthy for sensitive groups" is shown as "Unhealthy (sensitive)" to
  fit the band, and a name wider than the value area is centred on the panel.
  [Air quality](../../../components/airgradient-common/include/air_quality.h) ·
  [Level names](../main/ui/ooa_ui_model.cpp)
- **CO₂, PM2.5, temperature and humidity trends.** The plot span (1 h by
  default) as a line, with the range and the current value above it. Before
  the first point the plot shows "Collecting data".
- **System.** Serial number, model, firmware version, uptime, the reason
  for the last reset, and the sensor status: "All OK", or "Check" and the
  sensors without a valid reading (VOC counts once the SGP41 reports a raw
  signal).

A mark row at the top shows which view is open. Temperatures use the unit
chosen in [Settings](#settings). Each value shows `-` until
its first valid average and returns to `-` when the producer reports it as
unavailable. [Sensor producer](sensor_producer.md) ·
[Home layouts](../main/display/screens/ooa_home_screen.cpp)

## From Readings to Pixels

1. At startup, after each sensor event, and after a touch input that changes
   the screen, the orchestrator passes its latest readings to
   `UIManager::build_update()`. The UI manager selects the screen of the
   current view, or the Settings screen, adds the readings, the units, the
   view marks of a Home screen (the view's position among the Home views,
   `ViewMarks`) and the data only that screen shows, and returns a
   `DisplayUpdate` by value: the `DisplayValues` snapshot of what to draw and
   the `RefreshRequest` of how and when to draw it. The screen data is a
   `std::variant` holding one kind: the level name of a glance screen, the plot
   of a trend screen, the device details and uptime of the System screen, or
   the Settings carousel; Summary holds none.
   [UI manager](../main/ui/ooa_ui_manager.cpp) · [Display types](../main/display/ooa_display_types.h)
2. The orchestrator submits the update to `DisplayService::update()`.
   The worker copies the latest pending snapshot under a mutex, then releases
   the mutex before drawing. Updates received during a transfer are eligible
   for the next frame. [Display service](../main/display/ooa_display_service.cpp)
3. The worker clears its framebuffer and calls the screen's drawing
   function: `draw_summary_screen()`, `draw_glance_screen()`,
   `draw_trend_screen()`, `draw_system_screen()` or
   `draw_settings_screen()`. It borrows
   the u8g2 renderer and draws the labels, units and values. The service
   configures the 250 × 122 landscape orientation and passes the complete
   frame to the SSD1680 with the requested refresh.
   [Home layouts](../main/display/screens/ooa_home_screen.cpp) ·
   [Panel interface and driver](../../../components/airgradient-display/README.md)

## Trend History

The UI manager keeps a trend of CO₂, PM2.5, temperature and humidity in RAM
for each plot span: 1 h, 24 h and 7 d. Each trend holds 180 points, one per
bucket of 1/180 of its span (20 s, 8 min and 56 min). Every published
average is added to the open bucket of each span, so changing the span shows
history already collected. When a bucket's time has
passed, it is closed as the mean of its samples, or as a gap when none
arrived; a gap breaks the line. The history starts empty at each boot.
[Trend](../main/ui/ooa_trend.h)

A snapshot carries the points as whole numbers in the shown unit
(temperature with one decimal, in °F when chosen; PM2.5 as US AQI when
chosen), oldest first. The axis limits are the range rounded out to
multiples of a step per reading: 100 ppm, 5 µg/m³ or 25 AQI, 1 degree and
5 %. [UI manager](../main/ui/ooa_ui_manager.cpp)

## Refresh Policy

`RefreshPolicy` decides when the worker draws and which refresh it uses.
It has no hardware or RTOS calls; the display service calls it under its
mutex. [Refresh policy](../main/display/ooa_refresh_policy.h)

Each update requests a refresh: partial (differential, no flash), fast (one
flash) or full (clears afterimages). Sensor updates ask for partial and are
drawn at most once per display refresh interval (5 s by default, set in
[Settings](#settings)); updates during that interval share the next
frame. An immediate request skips the wait; a view change is immediate and
asks for fast, a change on the Settings screen asks for partial. Requests
merged before the worker draws keep the strongest refresh of their kind, and
an immediate request keeps its own refresh even when an interval update is
pending.

The policy makes a refresh full for the first image, after a failed
refresh, and when 3 minutes have passed since the last full one, which
clears afterimages. A failed
refresh is logged and retried after the interval using the latest snapshot.
A partial refresh sends the whole frame as its region.

## Touch Input

The touch service reports each pad as pressed, then as a short press when
released within 1 s, or as a long press once it has been held 1 s.
[Touch service](touch.md) The UI manager turns these actions into UI
inputs: **Left** and **Right** act when pressed; the middle pad
(`TouchPad::Select`) acts on its short press, a **middle tap**, or, while
still held, on its long press, a **middle hold**. The UI model applies the
input to the UI state and reports which refresh the screen needs, if any,
and whether a setting changed. On Home, a middle tap opens Settings and a
middle hold returns to Summary with a full refresh.
[UI manager](../main/ui/ooa_ui_manager.cpp) · [UI model](../main/ui/ooa_ui_model.h)

## Settings

Settings is a carousel; left and right scroll it and wrap around, and the
centre item is filled. The title reads "Settings", or "Settings > Display"
inside a group, and the top right shows the centre item's position. The pad
legend names left and right, with a dot for the middle pad.

The main carousel holds Exit, Display and Maintenance. A middle tap on Exit
returns Home, and on a group opens it at its first item, "‹ Settings",
which returns to the main carousel at that group. In the Display group, a
middle tap steps the centre item to its next value. A middle hold returns
Home from any item, and Settings opens again at Exit.
[Settings layout](../main/display/screens/ooa_settings_screen.cpp)

The Maintenance group holds two actions:

- **Touch test** opens a page with a cell per pad that counts its touches
  from zero. A middle hold returns to the Maintenance group.
- **Reset settings** opens a Confirm page: the question, what the action
  does, and No and Yes buttons with No chosen first. Left chooses No, right
  Yes, and a middle tap applies the choice and returns to the group. Yes
  restores every setting to its default through `Settings::reset()`, in
  every control mode. A middle hold returns Home without a change.
  [Persistent settings](settings.md#reset-and-storage-failures)

Screen navigation: an arrow labelled with an item is a middle tap on that
item. Left and right only scroll or choose, so they are left out.

```mermaid
flowchart TD
    Home --> Settings
    Settings -- Exit or middle hold --> Home
    Settings -- Display --> Display["Settings > Display"]
    Settings -- Maintenance --> Maintenance["Settings > Maintenance"]
    Display -- ‹ Settings --> Settings
    Display -- middle hold --> Home
    Maintenance -- ‹ Settings --> Settings
    Maintenance -- middle hold --> Home
    Maintenance -- Touch test --> TouchTest["Touch test"]
    TouchTest -- middle hold --> Maintenance
    Maintenance -- Reset settings --> Confirm
    Confirm -- No or Yes --> Maintenance
    Confirm -- middle hold --> Home
```

| Item | Field | Values | Default |
|---|---|---|---|
| Frontlight | `display_brightness` | Off, Low, Med, High (0, 33, 67, 100 %: about 0, 5, 10, 15 % duty) | High |
| Temperature | `temperature_unit` | °C, °F | °C |
| PM2.5 unit | `pm_standard` | µg/m³, US AQI | µg/m³ |
| Display refresh | `display_refresh_interval` | 5, 15, 30, 60 s | 5 s |
| Plot span | `plot_span` | 1 h, 24 h, 7 d | 1 h |

The page edits a copy of the settings in effect. Each change is a local
update through `Settings`, which checks configuration control and saves it.
A refused or failed update leaves the page showing the value in effect. A
frontlight brightness that is not one of the four levels, for example one
set by the cloud, shows as "Custom"; a middle tap then moves to the next level
above it. Each plot span keeps its own trend history, so changing the span
shows the history already collected for it.
[Persistent settings](settings.md) · [Choices](../main/ooa_settings.h)

## Frontlight

The board initializes the frontlight at 0% duty. The orchestrator applies
the saved `display_brightness` at startup, which defaults to 100%, and again
after it changes. [Persistent settings](settings.md)

`set_frontlight_brightness(percent)` accepts 0–100. The driver maps this
range linearly to 0–15% duty on GPIO3 using active-high PWM at 5 kHz.
Zero turns the light off. At 100% brightness, the output uses 153 of 1024
ticks per period (14.94% duty). Brightness changes take effect independently
of panel refresh. An unavailable frontlight, an out-of-range value, or a failed write
returns `false`. A frontlight initialization failure still allows the panel
to start. [LEDC frontlight](../main/display/ooa_ledc_frontlight.cpp)

[Display service tests](../tests/ooa_display_service.tests.cpp) cover layout,
refresh batching, refresh modes, failure recovery, and independent brightness control.
[Settings tests](../tests/ooa_settings.tests.cpp) cover defaults, saving
and loading, and values that keep their default.
[Refresh policy tests](../tests/ooa_refresh_policy.tests.cpp) cover the interval,
merging, immediate requests, and when a refresh becomes full.
[UI manager tests](../tests/ooa_ui_manager.tests.cpp) check that each
snapshot preserves its own copy of the readings, that touch actions become
the expected inputs, that glance updates carry their level and refresh,
and that trend and System snapshots carry their points and device details.
[Trend tests](../tests/ooa_trend.tests.cpp) cover bucket means, gaps and the
oldest point dropping out.
[UI model tests](../tests/ooa_ui_model.tests.cpp) cover view navigation and
the CO₂ and PM2.5 levels.
