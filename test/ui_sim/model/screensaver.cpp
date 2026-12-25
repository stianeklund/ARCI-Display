// The screensaver with the requests of the console. The backlight and the sending of commands are replaced.
#include "screensaver.h"

#include <cstdio>
#include <string>
#include <utility>

#include "esp_lvgl_port.h"
#include "gfx/lcd_init.h"
#include "radio/radio_subjects.h"
#include "sim.h"
#include "uart.h"

namespace {
int s_level = 120, s_last_level = 120;  // Of the backlight
std::string s_sent;
int s_keys = 0;  // Presses of the key under the finger
int s_failures = 0;

void check(bool good, const char *what) {
    if (good) return;
    std::printf("FAILED: %s\n", what);
    s_failures++;
}

void touch() {
    sim_touch(true, 40, 24);
    sim_run(60);
    sim_touch(false, 40, 24);
    sim_run(60);
}

bool dark() {
    check(lv_subject_get_int(&radio_backlight_subject) == s_level, "the screens are told the level");
    return s_level == 0;
}

void test_touch_wakes_without_a_key() {
    touch();
    check(s_keys == 1, "the key works while the display is lit");
    screensaver_request_backlight(0);
    check(screensaver_is_active(), "the next request already sees the display as dark");
    sim_run(100);
    check(dark() && std::exchange(s_sent, {}) == "UIPS0;", "the console makes the display dark");
    touch();
    check(s_level == 120 && std::exchange(s_sent, {}) == "UIPS1;", "a touch wakes it, with the level it had");
    check(s_keys == 1, "the touch that wakes does not reach the key");
    touch();
    check(s_keys == 2, "the next touch does");
}

void test_console_wakes() {
    screensaver_request_backlight(0);
    sim_run(100);
    screensaver_request_backlight(200);
    sim_run(100);
    check(s_level == 200 && !screensaver_is_active(), "a level of the console wakes the display");
    screensaver_request_backlight(0);
    sim_run(100);
    screensaver_request_wake();
    sim_run(100);
    check(s_level == 200, "a wake request gives the last level");
    screensaver_request_backlight(0);
    screensaver_request_wake();
    sim_run(100);
    check(!dark(), "the last of two requests counts");
    screensaver_request_backlight(80);
    screensaver_request_wake();
    sim_run(100);
    check(s_level == 80, "a level is not lost when a wake request follows");
}

void test_no_touch_for_a_time() {
    screensaver_set_timeout(SCREENSAVER_5_MIN);
    touch();
    sim_run(290'000);
    check(!dark(), "not dark before the time");
    screensaver_request_wake();
    sim_run(290'000);
    check(!dark(), "a wake request starts the time again");
    sim_run(15'000);
    check(dark(), "dark after the time");
    lv_subject_set_int(&radio_tx_status_subject, 1);
    check(s_level == 80 && !screensaver_is_active(), "a transmission wakes it");
}

void test_brightness_of_the_settings() {
    touch();
    s_sent.clear();
    screensaver_set_brightness(0);
    check(s_level == 1 && !screensaver_is_active(), "the lowest brightness is not dark");
    check(!dark(), "the lowest brightness is told");
    screensaver_set_brightness(200);
    check(!dark() && s_level == 200, "another brightness is told");
}

// The settings can put a new screen in place while the display is dark
void test_new_screen_in_the_dark() {
    const int keys = s_keys;
    screensaver_request_backlight(0);
    sim_run(100);
    lv_obj_t *screen = lv_obj_create(nullptr);
    lv_obj_add_event_cb(screen, [](lv_event_t *) { s_keys++; }, LV_EVENT_PRESSED, nullptr);
    lv_screen_load(screen);
    touch();
    check(!dark() && s_keys == keys, "the touch that wakes does not reach a new screen");
    touch();
    check(s_keys == keys + 1, "the next touch does");
}

// A finger that was there before the dark neither goes on nor wakes the display
void test_dark_under_the_finger() {
    static int released = 0;
    lv_obj_add_event_cb(lv_screen_active(), [](lv_event_t *) { released++; }, LV_EVENT_RELEASED, nullptr);
    sim_touch(true, 40, 24);
    sim_run(60);
    screensaver_request_backlight(0);
    sim_run(500);
    check(dark(), "a finger that stays does not wake the display");
    sim_touch(false, 40, 24);
    sim_run(60);
    check(dark() && released == 0, "lifting it reaches neither the display nor the key");
    touch();
    check(!dark(), "the next touch wakes it");
}
}  // namespace

void lcd_set_backlight_level(uint8_t level) {
    s_level = level;
    if (level > 0) s_last_level = level;
}
uint8_t lcd_get_backlight_level(void) { return static_cast<uint8_t>(s_level); }
void lcd_set_backlight_enabled(bool enabled) { s_level = enabled ? s_last_level : 0; }
esp_err_t uart_write_raw(const char *data, size_t length) {
    s_sent.append(data, length);
    return ESP_OK;
}

int main() {
    sim_init(80, 48, 80 * 20, false);
    check(radio_subjects_init() == ESP_OK, "the subjects");
    lv_obj_add_event_cb(lv_screen_active(), [](lv_event_t *) { s_keys++; }, LV_EVENT_PRESSED, nullptr);
    g_drawing = true;
    check(screensaver_init() == ESP_OK, "the start, while the first screen is drawn");
    g_drawing = false;

    test_touch_wakes_without_a_key();
    test_console_wakes();
    test_no_touch_for_a_time();
    test_brightness_of_the_settings();
    test_new_screen_in_the_dark();
    test_dark_under_the_finger();

    if (s_failures == 0) std::printf("ok\n");
    return s_failures == 0 ? 0 : 1;
}
