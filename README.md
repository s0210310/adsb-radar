# adsb-radar

A small desktop radar screen showing live aircraft (ADS-B) on a round 1.28" display.

Aircraft data comes from [adsb.fi](https://adsb.fi), with [adsb.lol](https://adsb.lol)
as backup. adsb.fi is for personal, non-commercial use only.

![The finished radar](docs/radar.jpg)

The printed case, with more photos and a video, is also on [MakerWorld](https://makerworld.com/en/models/3967674-plane-radar-with-knob-live-flights-on-esp32).

## Hardware

- ESP32-WROOM-32D dev board, 30 pins, USB-C (marked HW-394)
- GC9A01 240x240 display module, 8 pins (marked M128-240240-8-V1.0)
- Bare EC11 rotary encoder with push switch, 5 pins, M7 thread, 6 mm knurled shaft

## Wiring

Disconnect USB while wiring. Follow the printed labels, not the pin order.

| Display | ESP32 |
|---|---|
| GND | GND |
| VCC | 3V3 |
| SCL | D18 |
| SDA | D23 |
| RES | D19 |
| DC | D21 |
| CS | D22 |
| BLK | D4 |

The bare encoder needs only wires: the ESP32's internal pull-ups and the firmware's
debouncing replace the usual resistors and capacitors.

| Encoder | ESP32 |
|---|---|
| Side with 3 pins: outer pin | D32 |
| Side with 3 pins: middle pin | GND |
| Side with 3 pins: other outer pin | D33 |
| Side with 2 pins: either pin | D25 |
| Side with 2 pins: the other pin | GND |

Pins are defined in `src/pins.h`.

## Install from the browser

No tools needed, only Chrome or Edge on a computer.

1. Download `adsb-radar.bin` from the [latest release](https://github.com/s0210310/adsb-radar/releases/latest).
2. Connect the ESP32 by USB and open [esptool-js](https://espressif.github.io/esptool-js/).
3. Click Connect under Program and choose the serial port. If it does not connect, hold BOOT.
4. Set the flash address to `0x0`, choose the file and click Program.
5. When it is done, press EN (reset) on the board.

This also erases saved settings, so a radar that was already set up has to be set up again.
The file is only for the original ESP32 (WROOM-32), not for the C3 or S3.

## Build and flash

    ~/.platformio/penv/bin/pio run -t upload
    ~/.platformio/penv/bin/pio device monitor

If the upload does not start, hold BOOT until it connects.

## First start

1. Scan the QR code on the radar to join its WiFi (`adsb-radar`).
2. The settings page opens by itself, or scan the second code.
3. Choose your WiFi, enter its password and your location, and save.

If the radar cannot connect within 20 seconds it shows the setup code again. It also
retries every minute, so a router restart needs no action.

Later, open the same page at `http://adsb-radar.local`, or hold the knob to see the
address. Anyone on your home network can open that page; it never shows the password.

If adsb.fi does not answer, the radar uses adsb.lol and updates every 30 seconds instead of
every 5, because adsb.lol allows 500 requests a day.

Your location is stored on the radar. It is rounded to about 1 km before it is sent
to the data source.

## Controls

| Knob | Serial monitor key | Action |
|---|---|---|
| Turn | `+` / `-` | Zoom: 5, 10, 25, 50, 100 nm, or 10, 20, 50, 100, 200 km |
| Click | `c` | Switch between zoom and aircraft selection |
| Double-click while selecting | `d` | Track the selected aircraft, or stop tracking it |
| Double-click while zooming | `d` | Stop tracking |
| Turn while selecting | `+` / `-` | Next / previous aircraft, nearest first |
| Hold | `h` | Options: units, sweep effect, outlines, settings page address |
| Hold while selecting | `h` | Photo of the aircraft; click to close |

Colours show altitude: amber below 10,000 ft, cyan below 25,000 ft, pink above,
grey if not reported. Aircraft on the ground are hidden at the two widest zoom steps.

Units are nautical miles, knots and feet, or kilometres, km/h and metres. The settings
page has the same choice.

## Courses and tracking

The radar records the course of every aircraft it receives. Selecting one shows it.

Tracking keeps the course and a white ring on screen while you zoom, and points to the
aircraft at the edge when it is out of range. It also asks adsb.lol once for roughly the
last few minutes before the radar first saw it. Not with your own data source.

## Shapes

Aircraft send their category, and the radar draws light aircraft, airliners, large jets,
helicopters, gliders and balloons differently. An arrowhead means a fast jet, or that the
category is unknown.

## Photos

Photos come from [airport-data.com](https://airport-data.com), found by registration or
else by ICAO address, and are shown with the photographer's name. They belong to their
photographers. Nothing is stored. Aircraft updates pause while a photo loads.

## Country outlines

Borders are grey, coasts blue. They can be switched off in the options or on the settings page.
The map covers the whole world except Antarctica, comes from [Natural Earth](https://www.naturalearthdata.com)
(public domain) and is accurate to about 1 to 2 km. Borders are as Natural Earth draws them, also where
countries disagree. `tools/map/make_map.py` makes the map file.

## Sweep effect

Aircraft appear when the sweep passes them, then fade until the next pass. The selected
and the tracked aircraft stay bright. Can be switched off in the options.

## Memory

The secure connection to the feed briefly needs over 60 KB. That is why the picture is
drawn in two halves through a 28.8 KB buffer. The serial monitor prints free memory every
10 seconds; the "lowest" value should stay above 10,000. For the same reason only the
nearest 96 aircraft are kept.

## Checking the screen without the board

    make -C tools/preview -j3

This runs the radar code on a computer, checks its behaviour and writes
screenshots to `.pio/preview`. Run `pio run` once first to download LovyanGFX.
The aircraft in the sample files are invented; `make_samples.py` writes them.

## Other firmware

- `tools/release.sh`: makes the single file for browser installation
- `pio run -e demo -t upload`: simulated aircraft, no WiFi
- `pio run -e portaltest -t upload`: tests the settings page, on a radar not set up yet

## Hardware test

    ~/.platformio/penv/bin/pio run -e hwtest -t upload

Shows labelled colour bands, radar rings and an encoder page. Without an encoder
the screens change every 6 seconds. With one, a short press changes screen,
turning adjusts the counter and backlight, and a long press resets the counter.

| Problem | Change |
|---|---|
| Colours look like a negative | `invert` in `src/display.h` |
| Red and blue swapped | `rgb_order` in `src/display.h` |
| Glitches or noise | `freq_write` from 80000000 to 40000000 in `src/display.h` |
| Encoder turns backwards | swap `PIN_ENC_A` and `PIN_ENC_B` in `src/pins.h` |
| Two clicks per count | `ENC_STEPS_PER_DETENT` to 2 |

## Case

`case/case.scad` is the case for OpenSCAD: a shell, a base with the back wall, and a knob.
All sizes are at the top of the file. They fit the boards listed above; other boards may differ, so print
the fit test first.
Ready-made files are in `case/stl`, already turned the right way up for printing; no supports needed.

`fit_test.stl` is the upper part of the front, 10 mm deep: check that the display
holes line up, the picture is centred in the window and the board clears the top wall. Correct the sizes
in `case.scad` if not, and export the parts again (set `part`, F6, F7).

| Screws | For |
|---|---|
| 4 x M2, 5 mm (not longer) | display; its holes are about 1.8 to 2 mm, so try one screw first (M1.6 or M1.7 if it does not pass) |
| 4 x M3, 8 mm (not shorter or longer), head at most 5.5 mm wide | ESP32, parts facing down and pins facing up |
| 4 x M2.5, 8 mm | base to shell: 2 from below, 2 at the back |

The display goes in with its pins at the top. The encoder goes in with its legs to the left and right;
the small tab on its front fits one of the two slots. To open the case, take out the four outer screws and
pull the base out backwards and slightly down.

## Licence

- Code: MIT, see [LICENSE](LICENSE)
- Case (everything in `case/`): [CC BY 4.0](case/LICENSE)

These do not cover the aircraft data or the photos the radar downloads. adsb.fi has
[its own terms](https://github.com/adsbfi/opendata), adsb.lol data is under the
[ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/), and photos belong to their photographers.

The firmware is built with [Arduino core for ESP32](https://github.com/espressif/arduino-esp32) (LGPL 2.1),
[LovyanGFX](https://github.com/lovyan03/LovyanGFX) (MIT and BSD 2-Clause) and
[ArduinoJson](https://github.com/bblanchon/ArduinoJson) (MIT).
