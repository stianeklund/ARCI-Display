# PC simulator for the new UI

Compiles the real UI code of the firmware (`main/ui/theme`, `widgets`, `main_screen`, `settings`) for the PC, draws it with
the same LVGL and draw buffer size as the boards, and compares every state with the design. No window and no hardware.

Needs clang, cmake, ninja, and Python with `pip install pillow numpy`. Build outside the project folder:

    cmake -G Ninja -S test/ui_sim -B <build> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
    ninja -C <build>
    python test/ui_sim/compare.py <build>                                       # everything
    python test/ui_sim/compare.py <build> SSB_receive --only 16,10,340,86       # one part, in logical units

The other programs check what is drawn again after a change, touch, and the fonts:

    ctest --test-dir <build> -j 8

`<build>/pictures/<state>_<size>_compare.png` shows ours, the design and the differences below each other:
red is wrong, yellow is a difference inside a word.

| Path | Content |
|---|---|
| `states/` | The values of each named state. `main_screen.cpp` shows them on the real `ui::MainScreen` |
| `tests/render.cpp` | Draws one state to a file and prints the touch areas |
| `tests/fonts.cpp` | Checks the characters, line height and kerning of the fonts, and cutting long names. Run it after `tools/make_ui_fonts.py` |
| `tests/key.cpp` | Text in two lines, and a held key that disappears |
| `tests/*_updates.cpp` | Counts the pixels and areas of small changes, compares each result with a complete redraw, and tries the touch areas |
| `tests/main_screen.cpp` | The whole main screen: every state after every other one, equal data, short messages, and taps all over it |
| `tests/strip.cpp` | The strip, with three meters and with one large meter: what opening, changing and closing draw, the 400 ms without touch, and that TUNE only answers to a finger put down and lifted on it |
| `tests/settings_touch.cpp` | The same for the settings pages: every key, holding, sliding |
| `model/` | `RadioModel`, the state of the radio behind the screens: transmissions, lost link, memory channels, turned values. The parser and the sending of commands are replaced, `esp/` holds small stand-ins for ESP-IDF headers |
| `model/main_view.cpp` | The main screen on top of that, with the real screensaver: messages of the radio in, touches out as CAT commands. Each result must be the same picture as its state in `states/`, which is saved as `main_view_*.png` |
| `model/screensaver.cpp` | The screensaver: requests of the console, touches, the time without touch, the brightness of the settings |
| `model/macros_page.cpp` | The macros page of the settings on top of the real `radio::MacroStore`: typing, limits, moving, deleting, and what ARCI is told |
| `model/settings_view.cpp` | The settings from the gear to CLOSE, with the real settings, subjects, macros, screensaver and main screen: every row, touches that wake a dark display, values of the radio, a lost link, transmitting, macros, memory after opening 50 times. `made_up_device.cpp` plays the radio, ARCI, the antenna switch and the board. Saves `settings_view_*.png` |
| `sim/` | Display in memory, simulated time and finger, counters for drawing work |
| `reference/` | The design, from the mockup with `import_reference.py` |
| `config/sdkconfig.h` | The LVGL options of the firmware. The LVGL version must be the one in `dependencies.lock` |
