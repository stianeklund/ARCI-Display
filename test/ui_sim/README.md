# PC simulator for the new UI

Compiles the real UI code of the firmware (`main/ui/theme`, `widgets`, `main_screen`, `settings`) for the PC, draws it with
the same LVGL and draw buffer size as the boards, and compares every state with the design. No window and no hardware.

Needs clang, cmake, ninja, and Python with `pip install pillow numpy`. Build outside the project folder:

    cmake -G Ninja -S test/ui_sim -B <build> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
    ninja -C <build>
    python test/ui_sim/compare.py <build>                                       # everything
    python test/ui_sim/compare.py <build> SSB_receive --only 16,10,340,86       # one part, in logical units

`<build>/pictures/<state>_<size>_compare.png` shows ours, the design and the differences below each other:
red is wrong, yellow is a difference inside a word.

| Path | Content |
|---|---|
| `states/` | Fills each part of the UI with the values of a named state |
| `tests/render.cpp` | Draws one state to a file and prints the touch areas |
| `sim/` | Display in memory, simulated time and finger, counters for drawing work |
| `reference/` | The design, from the mockup with `import_reference.py` |
| `config/sdkconfig.h` | The LVGL options of the firmware. The LVGL version must be the one in `dependencies.lock` |
