# Screen dump

A picture of what the display really shows, read from its memory over the USB cable. It is exact to the pixel, needs no camera, and shows the waterfall, which goes past LVGL and is therefore missing in an LVGL snapshot.

For the ESP32-P4 with the 1280x720 display. The PC simulator (`test/ui_sim`) is quicker for a screen without live data.

The firmware does not hold this code. It is put into a test build and taken out again.

## Steps

1. Copy `screen_dump.cpp` and `screen_dump.h` to `main/gfx/`. Everything there is built in, after CMake has run once more (`idf.py reconfigure`).
2. In `main/main.cpp`, include `screen_dump.h`. After the line that logs "LVGL initialized", add:

   ```cpp
   lv_lock();
   screen_dump::start(panel_handle, 100'000);  // One picture, 100 s after the start
   lv_unlock();
   ```

3. Build and flash. The display must be on the radio profile that you want it to connect to: it connects by itself after a restart if that is set.
4. On the PC, with the Python of ESP-IDF, because it has pyserial:

   ```
   python tools/screen_dump/screen_dump.py COM28 screen.png --restart
   ```

   A recorded log works too: give the file in place of the port. No other program may hold the port.
5. Delete the two files from `main/gfx/`, put `main.cpp` back, and flash a normal build.

## Size and time

| Call | Picture | In the log |
|---|---|---|
| `start(panel, ms)` | 640x360, every second pixel | about 1 minute |
| `start(panel, ms, 1)` | 1280x720 | about 4 minutes, and 1.8 MB of PSRAM |

`start(panel, ms, 2, 5)` takes five pictures, `ms` apart. Leave time for each to be written. On the PC, add `--pictures 5`.

To show a certain state, such as transmit or an open strip, set it in the test build just before the picture. Do not key the radio for it.

## How it works

- The LVGL task waits until the waterfall's last copy is done, then copies the frame buffer (`esp_lcd_dpi_panel_get_frame_buffer`). Nothing draws meanwhile, so the picture is whole.
- The panel stands upright, so the picture lies turned by 90 degrees in memory. The copy turns it back.
- A task of low priority writes the pixels (RGB565) as base64 in short log lines, between `SCREENDUMP BEGIN` and `SCREENDUMP END`. Other log lines may lie between.
- The script puts the rows together. A row that did not come whole is magenta, and the script says how many there are.

Do not measure sound or speed in a build with this: the log and the copy disturb both.

A recorded log holds network names and addresses. Do not add it to the repository.
