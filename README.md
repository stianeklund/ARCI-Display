# ARCI-Display

A 5-inch touchscreen for the Kenwood TS-590SG. It shows the state of the radio live, and sets mode, band, filter, notch and more by touch.

![Main screen in split: meters, filter, both frequencies, functions and macro names](assets/ui/Split_pile_up.png)

The display is made for ARCI, a control unit with knobs and keys that sits between the display and the radio. The knobs stay on ARCI. The screen shows what they do, and touch does what ARCI has no key for.

## The main screen

- **The frequency comes first.** Nothing covers it, and split or a strip of choices does not move it. With a waterfall it stands smaller above it, or in the top panel. In split, the second frequency stands below it, with the transmit VFO in a red frame.
- **Meters with one segment for each step the radio reports:** S, power, ALC, compression and SWR.
- **The filter as it is:** its real edges in Hz, and the notch cut out of it.
- **What changes rarely stays out of the way.** AF and RF gain show while they are turned, and MUTE while the AF gain is 0. Data mode is a `-D` after the mode.
- **Color has a meaning:** amber is on, green is receive, red is transmit or past a limit, gray is off.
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
| Drag the edges. Turning the FILTER / MULTI knob of ARCI (SHIFT/WIDTH on older fronts) shows it too | Drag the amber line, or use − and + |

| Band | Typed frequency |
|---|---|
| ![Band keys from 160 to 6 meters](assets/ui/Choose_band.png) | ![Number keys and a typed frequency](assets/ui/Type_a_frequency_complete.png) |
| Tap BAND or the frequency | TYPE opens the number keys |

Mode, AGC, NR, NB and the antenna tuner work the same way, and so do the antennas when Settings > Display > ANT button is ON. What must not change on air, such as the band or the antenna, is refused while transmitting, and the screen says why.

## Make it yours

Settings > Display changes what the main screen shows. With the [client of a radio unit](#in-place-of-an-rrc-control-unit), so does Settings > Waterfall.

| One large meter | Macros by touch |
|---|---|
| ![One large S meter](assets/ui/Large_SSB_receive.png) | ![The macros of F1 to F6 as keys](assets/ui/Large_Names_off_Choose_F_key.png) |
| Instead of three small ones. Beside the filter it has the S meter of the last minute, or power and SWR of your last transmission | With one large meter and F-key labels set to TOUCH KEY, F-KEYS opens them. Macros that transmit have a red frame |

| Settings | Antennas |
|---|---|
| ![Settings of the display](assets/ui/Settings_display.png) | ![Antennas of the switch](assets/ui/Settings_antennas.png) |
| Display, Audio, CW, Antennas, Macros, and CAT & system. With the client of a radio unit also Waterfall and Remote. Tap a setting and change it at the bottom. No page scrolls | The antennas of a network antenna switch. Without one: ANT 1 and ANT 2 of the radio |

| Macros | Macro editor |
|---|---|
| ![Macros on the F-keys](assets/ui/Settings_macros.png) | ![Editor with keyboard](assets/ui/Edit_macro.png) |
| Up to 50, on press and hold of F1 to F6. ARCI keeps and runs them | Name, key and CAT commands, edited on the screen |

Normally the knob is the filter: SHIFT and WIDTH change it, and a hold resets it (in FM it switches narrow). While RIT or XIT is on, SHIFT is its offset. A push opens the MULTI menu of ARCI, where WIDTH takes the item and SHIFT changes the value.

The knob also works in the open settings. An amber bar shows where it is:

| Bar | WIDTH | SHIFT | Push | Hold |
|---|---|---|---|---|
| In the menu | Another section | | Into the rows | Closes the settings |
| At a row | Another row | Changes it | Presses RESTART | Back to the menu |

The menu, the rows and the options go on from the last to the first. A level stops at its ends. In the settings the antennas and the macros need touch, and on Remote the connection, the profile and the radio unit.

The knob does the same in the choices that open at the bottom of the main screen:

| Choices | WIDTH | SHIFT | Push | Hold |
|---|---|---|---|---|
| NR, NB, NOTCH, AGC | Switches to another option | Turns its level | Closes them | Closes them |
| MODE, BAND, TUNER, ANTENNA, F-KEYS, FREQ | Moves the bar | | Chooses the option with the bar | Closes them |
| WATERFALL | Moves the bar | | Presses the key with the bar, and the choices stay | Closes them |

So nothing transmits, runs a macro or changes the band by turning alone. With FILTER open the knob is the filter, as always. While LISTEN is on, it is the listening filter, there and on the main screen. This needs a current ARCI: the choices need `UISN2`, and the knob for LISTEN needs `UISN3`.

## In place of an RRC control unit

On the ESP32-P4 boards the display can also do the job of an RRC-1258 control unit. It calls the radio unit over WiFi and carries the sound, CAT, PTT and CW. The radio unit must run [OpenRRC](https://github.com/stianeklund/OpenRRC) in program mode 20, "Kenwood CAT controller". The client is off in a normal build, see [Build with the client](#build-with-the-client).

| Waterfall OFF | SMALL | LARGE |
|---|---|---|
| ![Main screen without a waterfall](assets/ui/Waterfall_off.png) | ![Spectrum and waterfall below the frequency](assets/ui/Waterfall_small.png) | ![Large spectrum and waterfall, the frequency at the top](assets/ui/Waterfall_large.png) |
| The large frequency | The sound below a smaller frequency | The frequency takes the place of the filter's picture |

| Waterfall settings | Audio |
|---|---|
| ![Settings of the waterfall](assets/ui/Settings_waterfall.png) | ![Audio settings with the client](assets/ui/Settings_audio_client.png) |
| How the sound is shown: size, colors, speed, contrast and noise | Left: the volumes, mic gain, LISTEN sound, full duplex and the mute after PTT off, kept in the display. Right: the radio's levels, kept in the radio |

- **Spectrum and waterfall** of the received and sent audio, not of the band. It is OFF at first. It spans just what the radio's filter passes, and is mirrored on the lower sideband, so that signals move the way the dial is turned. On transmit it shows the microphone, in CW the sidetone. With SMALL, Deck size chooses a slim or a tall row of mode, band and the others below it.
- **Its settings:** colors BLUE or CLASSIC; speed RAPID, FAST, SLOW or LONG (over a minute of sound in LARGE, for FT8); gain, contrast and averaging; flatten, which evens out the noise (AUTO: in the data modes); noise cleaning; and the waveform of your audio on transmit. Hold the waterfall for gain, contrast, averaging, flatten and speed. In LARGE a tap on it opens the filter.
- **LISTEN**, in the FILTER choices, opens the radio's filter wide for the waterfall, while you hear only a part of it through a filter in the display. The speaker and the PC can each get the filtered or the wide sound. In SSB it opens to 5 kHz, or to 3.4 kHz with SSB view in LISTEN on the Waterfall page. FM has no LISTEN.
- **CW with a local sidetone:** paddle, reversed paddle or straight key on the KEY jack, with its own volume and pitch. A contact that is closed at start keys nothing until it has opened.
- **PC sound card over USB** (a build option): the PC gets the radio's sound at its own level, for FT8 and other digital modes. The other direction is not made yet: what the PC plays does not reach the radio.
- **Remote** has the connection, five profiles for radio units, the delays and a transmit time limit. While connected it says how much of the sound is lost.

The pictures are drawn by the firmware's own UI code in the [PC simulator](test/ui_sim/README.md), with example values. The waterfall pictures are frames of the feature video: recorded FT8, drawn by the firmware's own waterfall code. All boards have the same layout. The [design specification](docs/design/ui-specification.md) describes every part: places, colors, and what each touch does.

## Supported hardware

| Board | Chip | Display | Resolution | CAT pins (TX / RX) |
|---|---|---|---|---|
| Sunton ESP32-8048S050C | ESP32-S3 | 5" RGB parallel IPS | 800x480 | GPIO17 / GPIO18 |
| Waveshare ESP32-P4-WIFI6 with the Waveshare 5-DSI-TOUCH-A display (HX8394) | ESP32-P4, with an ESP32-C6 for WiFi | 5" MIPI-DSI IPS | 1280x720 | GPIO3 / GPIO2, see below |
| Guition JC-ESP32P4-M3-DEV with the same display, see below | ESP32-P4, with an ESP32-C6 for WiFi | 5" MIPI-DSI IPS | 1280x720 | GPIO3 / GPIO2 |

- All need 16 MB of flash and PSRAM.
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

### Build with the client

Only for the ESP32-P4. Set these in `idf.py menuconfig`, under "OpenRRC client":

| Option | At first | Effect |
|---|---|---|
| `RRC_CLIENT` | off | The client, and the settings pages Remote and Waterfall |
| `RRC_TRANSMIT` | off | Allows transmitting. Without it the display only receives |
| `RRC_USB_AUDIO` | off | The PC sound card over USB |

`sdkconfig.client` sets all three. `tools/check_builds.ps1`, run in an ESP-IDF PowerShell, builds both chips, and the ESP32-P4 also with the client.

The pins for the paddle, the straight key, PTT and the CAT port to ARCI's radio side are there too. Enter the address, user and password of the radio unit on the display, under Settings > Remote. A password set in `menuconfig` is stored as text in the `sdkconfig` and in the firmware, so never commit or share those.

The [plan of the client](docs/openrrc-client/plan.md) has the pins of each board, the USB socket to use, and what is still open.

## Display stability (ESP32-S3)

The panel is refreshed continuously from external PSRAM. If the PSRAM falls behind, the panel receives late data and the picture jumps sideways. Three things in the project deal with this:

- **Frame buffer position** (`main/gfx/lcd_init.cpp`): the buffer must start 32 bytes into a 64-byte block, with 64-byte DMA bursts. The app allocates it itself because the RGB driver only aligns to 32 bytes, so any change to earlier allocations could move it to a bad position.
- **`CONFIG_LCD_RGB_RESTART_IN_VSYNC=y`**: limits any remaining slip to a single frame.
- **Small flash writes** (`main/gfx/flash_write_limit.cpp`): flash shares the bus with PSRAM, so it is written 8 bytes at a time, and saving a setting does not break up the picture.

Measured on ESP-IDF 6.1.1 with LVGL 9.5.0 (LVGL 9.6.1 gave 0 and 110-115) and the menus in constant use, as late frames per 50 seconds (about 1950 frames):

| Start within the 64-byte block | Late frames |
|---|---|
| 32 bytes | 0, 0, 0 |
| 0 bytes | 116, 106, 111 |

An offset of 48 bytes and DMA bursts of 16 or 32 bytes were also bad. These did not solve it: bounce buffers, a 14 MHz pixel clock, and a 32 KB instruction cache. Why the position matters this much is not known.

The 32 KB instruction cache is on all the same, because drawing is faster with it. Drawing is also faster because the display driver, not LVGL, turns the picture while it copies it.

## Project structure

```
main/
  cat_parser, cat_polling, uart   # CAT: reads the answers, asks the questions
  gfx/                            # Panel, touch and LVGL start
  radio/                          # The rules, without LVGL: meters, transmit state, filter, macros
  ui/theme/, ui/widgets/          # Colors, scale and fonts, and the parts that are drawn
  ui/main_screen/, ui/settings/   # The two screens
  remote/                         # Joins the screens and the client of a radio unit
components/
  rrc_client/, openrrc_core/      # The client of a radio unit, and OpenRRC's protocol code
  board_audio/, usb_audio/        # Speaker and microphone, and the PC sound card
  sound_scope/                    # Spectrum and waterfall
assets/fonts/                     # The font Vernier
patches/                          # Fixes to downloaded components, for the ESP32-P4
docs/                             # Design specification, and the plan of the client
test/radio/                       # Tests of the rules, on the PC
test/ui_sim/                      # Draws and tests the real screens on the PC
tools/                            # Font files, CAT over USB, USB sound test, build check, pictures of the real screen
```

## Tests

All run on the PC and need clang, CMake and Ninja. The first also needs `IDF_PATH`, for Unity. The second needs LVGL in `managed_components`, so build the firmware once before it.

```bash
# The rules
cmake -G Ninja -S test/radio -B <build folder> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
ninja -C <build folder> && ctest --test-dir <build folder>

# The screens
cmake -G Ninja -S test/ui_sim -B <other build folder> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
ninja -C <other build folder> && ctest --test-dir <other build folder>
```

The screen tests include random stress tests: CAT messages, also broken ones, fingers, knob clicks and choices. [test/ui_sim/README.md](test/ui_sim/README.md) tells how the screens are compared with their approved pictures.

`test/rrc_client`, `test/sound_scope` and `test/usb_audio` test the client, the waterfall and the PC sound card. They are built like the first. The ones of the waterfall take about six minutes.

## License

Released under the [GNU AGPL v3](LICENSE).

The font Vernier is under the [SIL Open Font License](assets/fonts/OFL.txt). It is based on Milford by Roger White, see [its origin](assets/fonts/ORIGIN.md).
