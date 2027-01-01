# PC simulator for the new UI

Compiles the real UI code of the firmware (`main/ui/theme`, `widgets`, `main_screen`, `settings`) for the PC, draws it with
the same LVGL and draw buffer size as the boards, and compares every state with pictures. No window and no hardware.

Needs clang, cmake, ninja, and Python with `pip install pillow numpy`. Build outside the project folder:

    cmake -G Ninja -S test/ui_sim -B <build> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
    ninja -C <build>
    python test/ui_sim/compare.py <build>                                       # everything
    python test/ui_sim/compare.py <build> SSB_receive --only 16,380,340,60      # one part, in logical units
    python test/ui_sim/compare.py <build> --approve Large_SSB_receive           # save ours as approved, without names: all

The other programs check what is drawn again after a change, touch, and the fonts:

    ctest --test-dir <build> -j 8

`stress_<size> <seed> <steps>` sends random CAT messages, also broken ones, fingers, knob clicks and choices to the main screen,
and checks that nothing old stays on it, that LVGL does not draw into the waterfall and that no memory is lost. ctest runs a
few short ones; a longer run with other seeds takes seconds. The same seed gives the same run, as long as the code is the same.

`feature_demo <scene> ...` plays a scene of the video of the features, on the UI of a build with the client of a radio unit
and with the real waterfall code. The tests do not build it. Build the target `feature_demo`, then
`python test/ui_sim/demo/make_feature_video.py <build>/feature_demo.exe <sound folder> <out folder>` makes the video. It
fails when the screen did not do what a caption says. The recordings it plays are not in the repository.

`<build>/pictures/<state>_<size>_compare.png` shows ours, the design and the differences below each other:
red is wrong, yellow is a difference inside a word.

There are two sets of pictures:

- `approved/` is our own main screen, the whole of it, with a list of the touch areas. Every pixel must be the same;
  `<build>/pictures/<state>_<size>_approved.png` shows a difference. After a change that is wanted, look at the new
  pictures, then save them with `--approve`.
- `reference/` has the settings. For the main screen it is the mockup, which the screen no longer follows:
  `compare.py` only takes the names of the states from it, and `tests/main_screen.cpp` the touch areas and what they do.

The settings (`Settings_*`) are no longer those of the mockup: their pictures in `reference/` are our own renders, approved
by looking at them, so every pixel must be the same, and so must the touch areas. `import_reference.py` leaves them alone.
The screens are compiled with `CONFIG_RRC_CLIENT`; a menu only gets the pages Waterfall and Remote, and a page the settings of
the client, when it is asked for, so all other states are as in a build without the client. Their names, addresses and passwords are
made up.

The mockup still says LINK LOST. In the states without ARCI the changed words come from our own renders, and
`Remote_lost` and `Large_Remote_lost` are copies of the link lost states with another mark. `import_reference.py` would
undo this.

The choices of the user stand before the name of a state: `Large_` one large meter, `Antenna_key_` the antenna as a touch
key, `Second_always_` the second frequency also without split, `Names_off_`, `Names_held_` and `Touch_key_` the F-key labels
(OFF, PRESS + HOLD, TOUCH KEY).
`Large_Antenna_key_SSB_receive` has two of them.

`Waterfall_` and `Waterfall_top_` stand before all of these: the setting Waterfall at SMALL (the frequencies in one row)
and at LARGE (the frequency in the top panel), with the received sound below, which only a build with the client has.
`Waterfall_` has Deck size at SLIM (the settings on one line), `Waterfall_tall_` at TALL (in two lines with headings).
LARGE is not called `Waterfall_large_`, because `Waterfall_Large_` (SMALL with one large meter) would be the same file
name on Windows. The mockup does not have these layouts.
The sound is drawn past LVGL by
`components/sound_scope`, so its area is black in these pictures; `model/made_up_sound_scope.cpp` stands in for the
component.

| Path | Content |
|---|---|
| `states/` | The values of each named state. `main_screen.cpp` shows them on the real `ui::MainScreen` |
| `tests/render.cpp` | Draws one state to a file and prints the touch areas |
| `tests/fonts.cpp` | Checks the characters, line height and kerning of the fonts, and cutting long names. Run it after `tools/make_ui_fonts.py` |
| `tests/key.cpp` | Text in two lines, and a held key that disappears |
| `tests/*_updates.cpp` | Counts the pixels and areas of small changes, compares each result with a complete redraw, and tries the touch areas |
| `tests/main_screen.cpp` | The whole main screen: every state after every other one, equal data, short messages, and taps all over it |
| `tests/strip.cpp` | The strip, with three meters and with one large meter: what opening, changing and closing draw, the 400 ms without touch, and that TUNE only answers to a finger put down and lifted on it |
| `tests/strip_choices.cpp` | The strips with choices and the keys to type a frequency: every key pressed, held and slid onto, the 400 ms, keys that are not available, what is drawn |
| `tests/word_places.cpp` | The ink of the function words and the bottom row: every word with its triangle at its own bar, and room between the widest values |
| `tests/meter_dots.cpp` | Every meter of both arrangements with 0 to 30 dots: the segments that are lit and their color, and the room between the figures of the scales |
| `tests/remote_logic.cpp` | The rules of the client settings without drawing: what the connection row says, which rows can be used, what the editor takes, what becomes of the password |
| `tests/settings_texts.cpp` | No text wider than its place, and the complete list of the labels of every page, with and without the client and the USB sound card |
| `tests/settings_touch.cpp` | The same for the settings pages: choosing a row, every key, holding, sliding, and that only a changed row is drawn again |
| `model/` | `RadioModel`, the state of the radio behind the screens: transmissions, lost link, memory channels, turned values. The parser and the sending of commands are replaced, `esp/` holds small stand-ins for ESP-IDF headers |
| `model/main_view.cpp` | The main screen on top of that, with the real screensaver: messages of the radio in, touches out as CAT commands. Each result must be the same picture as its state in `states/`, which is saved as `main_view_*.png` |
| `model/main_view_strips.cpp` | Every strip on the same main screen: each option with its exact commands, every reason to close, what is refused, a typed frequency, memory after opening 50 times |
| `model/main_view_choices.cpp` | The choices of the main screen changed while it works: the pictures, what each touch then sends, the room between the second frequency and a strip, memory |
| `model/main_view_macros.cpp` | The strip that runs the macros of F1 to F6: when it exists, that only a finger lifted from its key sends, empty keys, every refusal, macros that change under the finger, the questions to ARCI when it opens and when the link returns, and answers that come late or not at all |
| `model/main_view_filter.cpp` | The receive filter on it: fingers on the large filter, what ends a pull, the notch that ARCI has open, what a drag draws while all meters move |
| `model/main_view_knobs.cpp` | The filter knobs of the console on it, with three meters and with one large: when the ruler opens and closes, and which changes are not a knob |
| `model/main_view_strip_knob.cpp` | The SHIFT/WIDTH knob of the console in the strips: when it goes there, each click and push with its exact commands, the bar, and that turning alone never transmits or changes band, mode or antenna |
| `model/main_view_filter_bench.h` | What these two share: the places of the handles, turning a knob, the answers of ARCI |
| `model/antenna_control.cpp` | The state and names of the antennas: the screens only see complete copies that arrive in the LVGL task |
| `model/antenna_link.cpp` | The task that sends the antenna to the server, with a slow network: nothing is sent on air or later than a second after the touch, and the screen is told |
| `model/arci_macros.h` | What ARCI answers when it is asked for its macros |
| `model/main_view_bench.h` | What all of these share: the messages of the radio, the macros of ARCI, the finger, what was sent, and the comparison with a state |
| `model/large_filter.cpp` | The large filter on top of its rules: what one step draws, each change against a complete redraw, and no text on another one |
| `model/large_filter_touch.cpp` | The same with fingers: every line can be taken and every step reached, and the commands for the radio are compared |
| `model/main_view_listen.cpp` | The listening filter: the key LISTEN, what the made-up radio is set to and the speaker gets, the knob of ARCI, a finger, the other owners of the knob, lock, transmit, no call and FM. It saves a picture of each as `listen_*.png` and checks that nothing was left undrawn |
| `model/main_view_mute.cpp` | MUTE in every meter layout, with and without the received sound and F-KEYS, and a turned value while muted |
| `model/screensaver.cpp` | The screensaver: requests of the console, touches, the time without touch, the brightness of the settings |
| `model/macros_page.cpp` | The macros page of the settings on top of the real `radio::MacroStore`: typing, limits, moving, deleting, and what ARCI is told |
| `model/remote_view.cpp` | The same in a build with the client of a radio unit, on top of a made-up client: the menu, the Remote and Waterfall pages, the editor, the added CW and audio rows with the keyer speed and the sidetone pitch, the CW speed and pitch handed to the client |
| `model/main_view_sound.cpp` | The sound below the frequencies: when the sound scope is opened, ticked, paused and closed, that LVGL never draws into its area meanwhile, what it is told on receive, transmit and in CW and with TX waveform, the rules of its scale, and the strip of its settings: tap and hold, its keys, the knob, and when it closes |
| `model/settings_view.cpp` | The settings from the gear to CLOSE, with the real settings, subjects, macros, screensaver and main screen: every setting of every page, the remembered page and setting, touches that wake a dark display, values of the radio, a lost link, transmitting, macros, the SHIFT/WIDTH knob of ARCI in the menu, through both columns and the restart question, memory after opening 50 times. `made_up_device.cpp` plays the radio, ARCI, the antenna switch and the board. Saves `settings_view_*.png` |
| `sim/` | Display in memory, simulated time and finger, counters for drawing work |
| `reference/` | The design, from the mockup with `import_reference.py` |
| `approved/` | Our own pictures of the main screen, saved with `compare.py --approve` |
| `config/sdkconfig.h` | The LVGL options of the firmware. The LVGL version must be the one in `dependencies.lock.esp32s3` and `dependencies.lock.esp32p4` |
