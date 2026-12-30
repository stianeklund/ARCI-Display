# ARCI-Display

A 5-inch touchscreen for the Kenwood TS-590SG. It shows the state of the radio live, and sets mode, band, filter, notch and more by touch.

![Main screen in split: meters, filter, both frequencies, functions and macro names](assets/ui/Split_pile_up.png)

The display is made for ARCI, a control unit with knobs and keys that sits between the display and the radio. The knobs stay on ARCI. The screen shows what they do, and touch does what ARCI has no key for.

## The main screen

- **The frequency comes first.** Nothing covers it, and it never moves. In split, the second frequency stands below it, with the transmit VFO in a red frame.
- **Meters with one segment for each step the radio reports:** S, power, ALC, compression and SWR.
- **The filter as it is:** its real edges in Hz, and the notch cut out of it.
- **What changes rarely stays out of the way.** AF and RF gain show while they are turned, and MUTE while the AF gain is 0. Data mode is a `-D` after the mode.
- **Colour has a meaning:** amber is on, green is receive, red is transmit or past a limit, grey is off.
- **Nothing jumps** between receive and transmit.

| Transmit | CW with RIT |
|---|---|
| ![Transmit with speech processor](assets/ui/Transmit_with_PROC.png) | ![CW with a 500 Hz filter and RIT](assets/ui/CW_with_RIT.png) |
| PWR takes the place of S, and COMP appears beside ALC. The filter is dimmed, because it has no effect now | The function names follow the mode: break-in and carrier level instead of VOX and processor |

## Touch

Tap a word with a triangle and its choices open in a strip at the bottom. The frequency and the meters stay in view.

| Filter | Notch |
|---|---|
| ![Large filter with both edges](assets/ui/Filter_by_touch.png) | ![Manual notch at 1150 Hz](assets/ui/Set_notch_by_touch.png) |
| Drag the edges. Turning a filter knob opens the same picture | Drag the amber line, or use − and + |

| Band | Typed frequency |
|---|---|
| ![Band keys from 160 to 6 metres](assets/ui/Choose_band.png) | ![Number keys and a typed frequency](assets/ui/Type_a_frequency_complete.png) |
| Tap BAND or the frequency | TYPE opens the number keys |

Mode, AGC, NR, NB, the antenna tuner and the antennas work the same way. What must not change on air, such as the band or the antenna, is refused while transmitting, and the screen says why.

## Make it yours

Settings > Display, and Meters & waterfall (Meters without the client of a radio unit), change what the main screen shows.

| One large meter | Macros by touch |
|---|---|
| ![One large S meter](assets/ui/Large_SSB_receive.png) | ![The macros of F1 to F6 as keys](assets/ui/Large_Names_off_Choose_F_key.png) |
| Instead of three small ones | With one large meter and F-key labels set to TOUCH KEY, F-KEYS opens them. Macros that transmit have a red frame |

| Settings | Antennas |
|---|---|
| ![Settings of the display](assets/ui/Settings_display.png) | ![Antennas of the switch](assets/ui/Settings_antennas.png) |
| Seven sections, and one more with the client of a radio unit. Tap a setting and change it at the bottom. No page scrolls | The antennas of a network antenna switch. Without one: ANT 1 and ANT 2 of the radio |

| Macros | Macro editor |
|---|---|
| ![Macros on the F-keys](assets/ui/Settings_macros.png) | ![Editor with keyboard](assets/ui/Edit_macro.png) |
| Up to 50, on press and hold of F1 to F6. ARCI keeps and runs them | Name, key and CAT commands, edited on the screen |

The SHIFT/WIDTH knob of ARCI also works in the open settings. An amber bar shows where it is:

| Bar | WIDTH | SHIFT | Push | Hold |
|---|---|---|---|---|
| In the menu | Another section | | Into the rows | Closes the settings |
| At a row | Another row | Changes it | Presses RESTART | Back to the menu |

The menu, the rows and the options go on from the last to the first. A level stops at its ends. In the settings the antennas, the macros and the page of the radio unit need touch.

The knob does the same in the choices that open at the bottom of the main screen:

| Choices | WIDTH | SHIFT | Push | Hold |
|---|---|---|---|---|
| NR, NB, NOTCH, AGC | Switches to another option | Turns its level | Closes them | Closes them |
| MODE, BAND, TUNER, ANTENNA, F-KEYS, FREQ | Moves the bar | | Chooses the option with the bar | Closes them |

So nothing transmits, runs a macro or changes the band by turning alone. With FILTER open the knob is the filter, as always. The console needs a version of ARCI that knows `UISN2`.

The pictures are drawn by the firmware's own UI code in the [PC simulator](test/ui_sim/README.md), with example values. Both boards have the same layout. The [design specification](docs/design/ui-specification.md) describes every part: places, colours, and what each touch does.

## Supported hardware

| Board | Chip | Display | Resolution | CAT pins (TX / RX) |
|---|---|---|---|---|
| Sunton ESP32-8048S050C | ESP32-S3 | 5" RGB parallel IPS | 800x480 | GPIO17 / GPIO18 |
| Waveshare ESP32-P4-WIFI6 with the Waveshare 5-DSI-TOUCH-A display (HX8394) | ESP32-P4, with an ESP32-C6 for WiFi | 5" MIPI-DSI IPS | 1280x720 | GPIO3 / GPIO2, see below |
| Guition JC-ESP32P4-M3-DEV with the same display, see below | ESP32-P4, with an ESP32-C6 for WiFi | 5" MIPI-DSI IPS | 1280x720 | GPIO3 / GPIO2 |

- Both need 16 MB of flash and PSRAM.
- **CAT on the Waveshare board:** GPIO3 is pin 14 of the header and GPIO2 is pin 15. The signals are 3.3 V, never connect RS-232 to them. So far this board has only been used with CAT over USB (`sdkconfig.usb_cat` and `tools/usb_cat_link.py`).
- **Guition board:** choose it under "ESP32-P4 board" in `idf.py menuconfig`. Its display socket J2 has 15 pins and takes the display's 12 cm DSI cable. The socket beside it is for a camera. GPIO3 is pin 11 of the header, GPIO2 is pin 9.
- **ESP32-P4 chip revision:** the defaults are for revision 1.x. For 3.x, remove the two `REV` lines from `sdkconfig.defaults.esp32p4`. One build cannot serve both.

## Prerequisites

- [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) v6.1.1 or newer
- Kenwood TS-590SG with ARCI, connected to the CAT pins. The baud rate is 57600 unless you change it
- Optional: WiFi, for the clock and for a network antenna switch. Network, antenna server, CAT pins and baud rate are set in `idf.py menuconfig`

## Quick start

```bash
git submodule update --init       # fetches OpenRRC, needed for the ESP32-P4

# ESP32-S3
idf.py set-target esp32s3
idf.py build
idf.py flash monitor

# ESP32-P4
idf.py set-target esp32p4
python patches/apply_patches.py   # fixes the display driver for ESP-IDF 6.x and WiFi reception
idf.py build
idf.py flash monitor
```

Target-specific configuration is handled automatically via `sdkconfig.defaults.esp32s3` and `sdkconfig.defaults.esp32p4`.

If an `sdkconfig` from before LVGL 9.6 fails to build with "LV_ASSERT_HANDLER_INCLUDE is deprecated", set `CONFIG_LV_ASSERT_HANDLER_INCLUDE=""` in it.

## Display stability (ESP32-S3)

The panel is refreshed continuously from external PSRAM. If the PSRAM falls behind, the panel receives late data and the picture jumps sideways. Two settings in the project deal with this:

- **Frame buffer position** (`main/gfx/lcd_init.cpp`): the buffer must start 32 bytes into a 64-byte block, with 64-byte DMA bursts. The app allocates it itself because the RGB driver only aligns to 32 bytes, so any change to earlier allocations could move it to a bad position.
- **`CONFIG_LCD_RGB_RESTART_IN_VSYNC=y`**: limits any remaining slip to a single frame.

Measured on ESP-IDF 6.1.1 with LVGL 9.5.0 (LVGL 9.6.1 gave 0 and 110-115) and the menus in constant use, as late frames per 50 seconds (about 1950 frames):

| Start within the 64-byte block | Late frames |
|---|---|
| 32 bytes | 0, 0, 0 |
| 0 bytes | 116, 106, 111 |

An offset of 48 bytes and DMA bursts of 16 or 32 bytes were also bad. These did not solve it: bounce buffers, a 14 MHz pixel clock, and a 32 KB instruction cache. Why the position matters this much is not known.

## Project structure

```
main/
  cat_parser, cat_polling, uart   # CAT: reads the answers, asks the questions
  gfx/                            # Panel, touch and LVGL start
  radio/                          # The rules, without LVGL: meters, transmit state, filter, macros
  ui/theme/, ui/widgets/          # Colours, scale and fonts, and the parts that are drawn
  ui/main_screen/, ui/settings/   # The two screens
assets/fonts/                     # The font Vernier
test/radio/                       # Tests of the rules, on the PC
test/ui_sim/                      # Draws and tests the real screens on the PC
tools/                            # Font files, and CAT over USB
```

## Tests

Both run on the PC and need clang, CMake and Ninja. The first also needs `IDF_PATH`, for Unity. The second needs LVGL in `managed_components`, so build the firmware once before it.

```bash
# The rules
cmake -G Ninja -S test/radio -B <build folder> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
ninja -C <build folder> && ctest --test-dir <build folder>

# The screens
cmake -G Ninja -S test/ui_sim -B <other build folder> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
ninja -C <other build folder> && ctest --test-dir <other build folder>
```

[test/ui_sim/README.md](test/ui_sim/README.md) tells how the screens are compared with the pictures of the design.

## License

Released under the [GNU AGPL v3](LICENSE).

The font Vernier is under the [SIL Open Font License](assets/fonts/OFL.txt). It is based on Milford by Roger White, see [its origin](assets/fonts/ORIGIN.md).
