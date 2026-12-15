# ONE gen 10

Firmware for the AirGradient ONE gen 10 indoor monitor (ESP32-C5). This build
covers the Home views and the Settings screen, the sensors that feed them, the
frontlight, the pad LEDs, WiFi (saved networks, setup over a hotspot or BLE),
the AirGradient cloud, firmware updates (OTA), a clock for the plots and the
LED bar.

## Start-up

Before Home opens, the screen names each step as it runs, as on gen 9:
Starting sensors (and the sensors that give no reading, if any), Connecting
to WiFi then WiFi connected with the SSID or No WiFi (Offline instead
when WiFi is off), and Warming up until the CO2, PM and temperature /
humidity sensors that were found give readings. Home then opens with data.
Pads pressed meanwhile are dropped. Waits and timeouts are in
[`main/board_config.h`](main/board_config.h).

## Network

[`main/network.cpp`](main/network.cpp) runs one task:

- **WiFi:** joins the saved networks through `airgradient-wifi`
  (`WifiStationService`; when the list is empty, the station config already in
  NVS is imported once) and tries again every 30 s while disconnected.
- **Cloud:** every 60 s fetches the device config and uploads the latest
  readings to `hw.airgradient.com` through `airgradient-client`. The config is
  logged, not applied yet. Settings > Network > Cloud Off turns this off.
- **Firmware updates:** while the cloud is on, checks once an hour through
  `airgradient-ota` ([`main/ota.cpp`](main/ota.cpp)) and restarts into a new
  image. App rollback is on: a new image marks itself valid once WiFi works,
  otherwise the bootloader returns to the previous one. The URL is `http://`
  for now.
- **Offline:** Settings > Network > Connection Offline saves the choice and restarts; the
  task then marks the image valid and ends, so WiFi and the cloud stay off.
- **While WiFi setup is open** BLE or the hotspot holds much of the heap, so
  the scheduled fetch, upload and update check wait until it closes. Only the
  check right after a network is joined runs, to send the app its status.
- **State:** two icons at the left of the Home top row, based on gen 9. The
  link icon: WiFi, WiFi with an exclamation mark (no WiFi or no cellular),
  signal bars (cellular) or aeroplane (offline); none while WiFi is
  starting. Next to it a cloud while the last fetch and upload succeeded.
  At the right a text for a state that needs attention: No WiFi, Server
  lost, Not registered (HTTP 400), Cloud off or Offline.

## Hardware

| Part | Connection |
|---|---|
| E-paper GDEY0213B74 (SSD1680), 250 x 122 landscape | SPI2: SCLK 0, MOSI 1, CS 2, DC 8, BUSY 9, RST 10 |
| Touch CAP1133 or CAP1203 (0x28), pads CS1 / CS2 / CS3 = left / middle / right | I2C: SDA 7, SCL 6; INT on GPIO 25 (not used, polled) |
| SHT4x (on board), SPL07-003 (on board), SPS30 (J5), Senseair S12 | I2C |
| Gas sensor board (SGP41) on J2: I2C, IO_EX5..7, power from 3.3 V (JP1 1-2, default) or GAS_EN (JP1 2-3) | I2C |
| Senseair S8 / S88 (Modbus) | LP UART pins, driven as UART1: RX 4, TX 5; R/T on GPIO 26 (not used) |
| PMS5003 (J4) | UART0: RX 12, TX 11 |
| TCA6408A I/O expander (0x20): P0 GAS_EN, P1 CE_COMM_RST, P2 CE_PW, P3 CE_EN, P5..P7 IO_EX5..7 | I2C (not used yet) |
| Cellular module connector J3 | UART1: TX 23, RX 24; power and reset on the expander (not used yet) |
| Frontlight | LEDC PWM on GPIO 3 |
| LED bar, 11 WS2812 | RMT on GPIO 27 |
| TPL5010 external watchdog | DONE on GPIO 15, fed every second |
| Back button SW1 (Boot2) | GPIO 28, low while pressed (also the download-mode strap) |
| Reset button SW2 | EN |

Pins are in [`main/board_config.h`](main/board_config.h).

## Screens and pads

- **Home:** nine views; left and right step through them and wrap around,
  middle opens Settings. Every view starts with the same top row: the
  connection icons, marks for the current view and a status text over a
  full-width rule. A missing sensor shows
  `not found`; a reading not yet valid shows `-`.
  - **Summary:** CO2 and PM2.5 side by side under black headers (name and
    unit), then temperature, humidity, pressure, VOC and NOx in five cells.
    With Layout set to Simple: no bars or grid; CO2 and PM2.5 as large
    figures centred in each half under a small name and unit at the left, a
    thin rule, then temperature,
    humidity (drop icon) and pressure with units only, and VOC over NOx in
    small type at the right.
    While the LED bar shows GO IAQS, the score (`6(B)`, letter smaller,
    under the category name) takes the column of the reading with the better GO IAQS
    sub-score, and that reading moves to the bottom row in place of VOC and
    NOx. On a tie the score keeps its column (PM2.5 at first).
  - **GO IAQS Score:** only in the views while the LED bar shows GO IAQS
    (Summary shows the score too then). The [GO IAQS Score](https://goaqs.org/) from PM2.5
    and CO2, 10 (best) to 0, with `/10`, the letter (A, B or Z) in a black box
    and the category (Good, Moderate, Unhealthy). Below: the 0 to 10 scale
    with the current score filled and the band names, then the dominant
    pollutant(s) and the PM2.5 and CO2 sub-scores.
    With Layout set to Simple: the score at 58 px; at the right the category
    in capitals with its letter (`MODERATE (B)`). Below: a bar of the three
    bands (Good outlined, Moderate filled, Unhealthy hatched) with a pointer at
    the score, then the dominant pollutant(s) as `Main cause`.
    Each sub-score maps the rounded concentration linearly within its band
    (PM2.5 0-10, 11-25, 26-100 µg/m³; CO2 450-800, 801-1400, 1401-5000 ppm).
    The score is the worst sub-score, one lower when both are equal and 7 or
    less.
  - **CO2** and **PM2.5:** name and unit at the left, the figure beside them
    at 58 px (38 px when it does not fit), and the level name in a black foot
    band, centred under the figure, or on the panel when it is wider.
    With Layout set to Simple: an 80 px face for the level on the left
    instead of its name; on the right the name and unit, and the figure below
    them at 50 px (38 px for five digits). Six faces (Good to Hazardous) follow
    the LED colour of each level ([`main/faces.cpp`](main/faces.cpp), 800 B
    each).
  - **Plots:** CO2, PM2.5, temperature and humidity over the span chosen in
    Settings (1 h, 24 h or 7 d). The top row gives the name, then min and
    max of the span in brackets (of the stored points), then the current
    value; a long name falls back to its short form (Temp, RH). The time axis
    is in clock time once SNTP has synced (ticks at :00/:15/:30/:45, every
    6 h, or each midnight labelled with the weekday; time zone
    `board::kTimezone`, UTC+7 for now), otherwise time before now (`-1 h`,
    `-45 min`, ...; `-168 h`, `-126 h`, `-84 h`, `-42 h`, `now` for 7 d).
    Every span keeps 180 points (one per 20 s, 8 min or 56 min) for all four
    readings at once, 11,136 B of RAM ([`main/trend.h`](main/trend.h)). A
    restart clears them. The plots look the same in both layouts.
  - **System:** S/N (WiFi MAC), model, firmware version, uptime, last reset
    reason, sensors (`All OK`, or `Check` and each sensor missing or not
    reading) and the network connection (SSID, or Offline).
- **Fonts:** as on GO, Helvetica for text and Logisoso for metric names and
  figures.
- **Levels:** ranges follow the AirGradient LED bar documentation: CO2 in 9
  levels up to above 3000 ppm, PM2.5 in 10 levels up to above 225.4 µg/m³.
  Names are the CO2 categories (Excellent, Acceptable, Not ideal, To be
  avoided, Unhealthy, Very unhealthy) and the US AQI categories of PM2.5
  (Good, Moderate, Unhealthy (sensitive), Unhealthy, Very unhealthy,
  Hazardous) ([`main/ui_model.cpp`](main/ui_model.cpp)).
- **Alert:** when CO2 or PM2.5 rises from below Unhealthy into Unhealthy or a
  worse level, Home switches to the Summary view and blinks that figure
  column, name included (inverted and normal in turn, partial refreshes of
  0.6 s) for 10 s, then returns to the view that was shown with a full
  refresh. A metric moved to the bottom row by the GO IAQS score blinks the
  whole area under the top row, unless the other metric's column blinks.
  When the other metric rises during the blinking, it joins with its new
  value and the 10 s start again. A touch ends the alert at once, back on the
  view that was shown, and then acts there. Rising further (Unhealthy to Very
  unhealthy), staying or falling back does not blink; dropping below
  Unhealthy and rising again does. A rise while Settings is open is recorded
  and does not alert later. Settings > Display > Unhealthy alert Off turns it
  off.
- **LED bar:** as on gen 9. The chosen metric fills one LED per level from the
  last LED down (nine at most; green, yellow, orange, red, purple, brown for
  the top level). LED 0 shows a connection problem: red for no
  WiFi, orange for server lost, violet for not registered. Connecting, from
  start-up on: one white LED runs while WiFi joins and one green LED while
  the server is reached (100 ms per step); the result then fills the bar for
  3 s: red (WiFi failed), green (server ok), orange (server failed) or violet
  (not registered). During WiFi setup: middle LED blue while waiting, one white
  LED running while joining, all white when joined, all red when joining
  failed. With the LED bar setting on GO IAQS the bar shows the score as on
  gen 9: 11 - score LEDs from the last LED down (score 10 lights one, score 0
  all eleven), blue for Good, orange for Moderate, red for Unhealthy; a
  connection problem clears the bar and lights only LED 0. The bar is off
  when the LED bar setting is Off. Its own task
  ([`main/ui.cpp`](main/ui.cpp) `led_task`) updates it every 100 ms.
- **Pad LEDs (CAP1133):** each LED is linked to its pad, lit at rest and dark
  under a finger. Settings > Display > Pad LEDs (Always on, 10 s, 30 s, 60 s) darkens them
  after that long without a touch or button press; the next one lights them.
- **Back button:** as on gen 9, held 2 s it shows the factory reset prompt
  with the seconds left (8 down to 1); held 10 s it erases WiFi and settings
  and restarts. Released earlier, the page that was shown returns.
- **CO2 ABC:** Settings > Maintenance > CO2 ABC sets the S8 automatic
  baseline calibration period: 1, 8 (default, as on gen 9), 30, 90 or 180
  days, or Off. It is written at boot and on change, only when the sensor
  holds another period. Factory reset leaves the S8 baseline as it is.
- **PM2.5 unit:** Settings > Display > PM2.5 unit shows PM2.5 in µg/m³ or as US AQI
  (2024 EPA breakpoints, `air_quality::pm25_to_us_aqi`) on Summary, the PM2.5
  view and its plot, limit line included. Levels, faces and the LED bar
  still follow µg/m³.
- **Settings:** three slots; left and right scroll and wrap around, middle
  changes the centre item or leaves on Exit. The pad legend names left and
  right only; the middle pad is a dot. A name too wide for its slot
  breaks onto two lines; Exit, Factory reset, Display, Network and
  Maintenance show their name only. Items:
  Exit, Display, Network and Maintenance. A value too wide for its slot uses
  a smaller font. Display, Network and Maintenance each open their own
  carousel, starting with Back (named "Settings"). The title of
  a group shows its path: "Settings" in the title font, a chevron, then the
  group name small (all small in the Simple layout). Display:
  Theme (Light / Dark), Layout (Full / Simple; Simple drops the Settings
  title, shows only the item name in the side slots and the pad legend as
  symbols), Frontlight (Off / Low / Med / High), LED bar (CO2 / PM2.5 /
  GO IAQS / Off), LED brightness (Low / Med / High / Max: 20, 50, 75, 100%),
  Pad LEDs, Unhealthy alert (On / Off), Temperature, PM2.5 unit (µg/m³ /
  US AQI), Display refresh (5, 15, 30, 60 s), Plot span (1 h / 24 h / 7 d).
  Defaults: Frontlight High, LED brightness Max, Display refresh 5 s, Plot
  span 1 h. Network: WiFi setup, Connection (Online / Offline; Offline
  turns WiFi and cloud off and restarts), Cloud (On / Off). Maintenance:
  Firmware update (checks now, cloud on or off), CO2 calibration (baseline to
  400 ppm), CO2 ABC, Touch test (counts each pad's touches; hold middle to
  leave), Reset settings (every setting back to its default except
  Connection and Cloud) and Factory reset (erases WiFi and settings, then
  restarts).
  Pages opened from a group return to it. Connection, Cloud, Layout, CO2
  calibration, Firmware update, Reset settings and Factory reset ask first on
  a Confirm page (No / Yes, No chosen; left No, right Yes, middle applies).
  CO2 calibration and Firmware update then show a Status page (CO2: "Starts
  in N s" counting down 60 s, then Calibrating, Calibrated, Failed or Not
  available; checking, download percent with a bar, up to date, no WiFi or
  failed); middle returns to Settings while the action goes on. During the
  countdown, middle or a hold cancels the calibration. Values are saved in
  NVS namespace `ui`.
- **Back to Home:** holding the middle pad for 1 s returns to the Home view
  from any page (closing WiFi setup, dropping a Confirm); on Home it returns
  to the first view (Summary) with a full refresh, which clears ghosting.
  Left and right act
  when touched; the middle pad acts when the finger lifts.
- **WiFi setup:** setup from `airgradient-provisioning`, one way at a time
  (both together leave too little heap for TLS). Middle on WiFi setup asks
  "Connect to Wi-Fi by" App (BLE for the AirGradient app, the default) or
  Hotspot (an open hotspot `airgradient-<serial>` with a captive portal on
  192.168.4.1); middle opens it. On the setup page a QR at the right links to
  the app or joins the hotspot, the text follows GO ("Scan to get the app",
  "Scan to join hotspot", "Waiting for app...", "Connect failed - try
  again"), the top right names the way (App / Hotspot) with its icon (icon only in Simple),
  left / right switch to the other way and middle closes setup. The network
  is saved and joined, and the client's "disable cloud" choice sets Cloud;
  setup closes by itself after 5 minutes. When offline the page says so
  and nothing opens.
- **Dark theme:** the panel border is driven black as well (border waveform
  0x04, LUT0; 0x05 in the light theme).

Screen and view changes use a fast refresh, scrolling and value changes a
partial refresh, and a theme change a full one. The driver promotes a fast
or partial refresh to a full one 3 minutes after the last full refresh, to
clear afterimages.

Screen logic is in [`main/ui_model.cpp`](main/ui_model.cpp), host-tested in
[`tests/`](tests/).

## Build

```sh
idf.py -C products/one-gen10 build
```

The partition table ([`partitions.csv`](partitions.csv)) has two 1,984 KB OTA
slots and a core dump partition.
