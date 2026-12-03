# ONE gen 10

Firmware for the AirGradient ONE gen 10 indoor monitor (ESP32-C5). This build
covers the Home views and the Settings screen, the sensors that feed them, the
frontlight, the pad LEDs, WiFi (saved networks, setup hotspot), firmware
updates (OTA) and a clock for the plots. There is no BLE provisioning, cloud
upload or LED bar yet.

## Firmware updates

[`main/ota.cpp`](main/ota.cpp) joins WiFi through `airgradient-wifi` (saved
networks; when the list is empty, the station config already in NVS is
imported once), then checks `hw.airgradient.com` once an hour through
`airgradient-ota` and restarts into a new image. App rollback is on: a new
image marks itself valid once WiFi works, otherwise the bootloader returns to
the previous one. `airgradient-ota` requires `airgradient-ble`, so NimBLE is
enabled; no code uses BLE yet, so none of it is linked. The URL is `http://`
for now.

## Hardware

| Part | Connection |
|---|---|
| E-paper GDEY0213B74 (SSD1680), 250 x 122 landscape | SPI2: SCLK 0, MOSI 1, CS 2, DC 8, BUSY 9, RST 10 |
| Touch CAP1133 or CAP1203 (0x28), pads CS1 / CS2 / CS3 = left / middle / right | I2C: SDA 7, SCL 6 |
| SHT40, SGP41, SPL07, SPS30, Senseair S12 | I2C |
| Senseair S88 (Modbus) | UART1: RX 4, TX 5 |
| PMS5003 | UART0: RX 12, TX 11 |
| Frontlight | LEDC PWM on GPIO 3 |
| TPL5010 external watchdog | DONE on GPIO 15, fed every second |

Pins are in [`main/board_config.h`](main/board_config.h).

## Screens and pads

- **Home:** eight views; left and right step through them and wrap around,
  middle opens Settings. Every view starts with the same top row: marks for
  the current view over a full-width rule. A missing sensor shows
  `not found`; a reading not yet valid shows `-`.
  - **Summary:** CO2 and PM2.5 side by side under black headers (name and
    unit), then temperature, humidity, pressure, VOC and NOx in five cells.
    With Layout set to Minimal: no bars or grid; CO2 and PM2.5 as large
    figures under a small name and unit, a thin rule, then temperature,
    humidity (drop icon) and pressure with units only, and VOC over NOx in
    small type at the right.
  - **CO2** and **PM2.5:** name and unit at the left, the figure beside them
    in the largest size that fits, and the level name in a black foot band.
    With Layout set to Minimal: an 80 px face for the level on the left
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
    `-45 min`, ...). Every span keeps 180 points (one per 20 s, 8 min or
    56 min) for all four readings at once, 11,136 B of RAM
    ([`main/trend.h`](main/trend.h)). A restart clears them.
  - **System:** S/N (WiFi MAC), model, firmware version, uptime, last reset
    reason, sensors (`All OK`, or `Check` and each sensor missing or not
    reading) and the network connection (none in this build).
- **Fonts:** as on GO, Helvetica for text and Logisoso for metric names and
  figures.
- **Levels:** ranges and names follow the AirGradient LED bar documentation:
  CO2 in 9 levels up to above 3000 ppm, PM2.5 in 10 levels up to above
  225.4 µg/m³; names from Good / Excellent to Hazardous
  ([`main/ui_model.cpp`](main/ui_model.cpp)).
- **Pad LEDs (CAP1133):** each LED is linked to its pad, lit at rest and dark
  under a finger.
- **Settings:** three slots; left and right scroll and wrap around, middle
  changes the centre item or leaves on Exit. Items: Exit, Frontlight
  (Off / Low / Med / High), Temp unit, Refresh (5 s to 1 min), Plot span
  (1 h / 24 h / 7 d), Theme (Light / Dark), Layout (Full / Minimal; Minimal
  drops the Settings title, shows only the item name in the side slots and
  the pad legend as symbols), WiFi setup (opens the setup hotspot).
- **WiFi setup:** middle on WiFi setup opens an open hotspot
  `airgradient-<serial>` with the captive portal from
  `airgradient-provisioning` (WiFi only; a stub stands in for the BLE server,
  so no BLE stack is linked). The page shows the steps (join the hotspot, open
  192.168.4.1, pick the network), then Joining, Connected or Closed. The
  network is saved and joined; any pad closes the hotspot, and it closes by
  itself after 5 minutes. Values are saved in NVS
  namespace `ui`.

Screen changes, scrolling and value changes use a partial refresh (no flash),
and a theme change a full one. The driver promotes the 21st
consecutive fast or partial refresh to a full one, to clear ghosting.

Screen logic is in [`main/ui_model.cpp`](main/ui_model.cpp), host-tested in
[`tests/`](tests/).

## Build

```sh
idf.py -C products/one-gen10 build
```

The partition table ([`partitions.csv`](partitions.csv)) has two 1,984 KB OTA
slots and a core dump partition.
