// The CAT parser on the answers to IF. The sending of commands and the queue to the LVGL task are replaced.
#include "cat_parser.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "cat_polling.h"
#include "gfx/lcd_init.h"
#include "macro_library.h"
#include "radio/radio_subject_updater.h"
#include "radio/radio_subjects.h"
#include "uart.h"

namespace {
int s_if_posts = 0;  // Of the IF data to the screens
int s_failures = 0;

void check(bool good, const char *what) {
    if (good) return;
    std::printf("FAILED: %s\n", what);
    s_failures++;
}

const kenwood_if_data_t &told() {
    return *static_cast<const kenwood_if_data_t *>(lv_subject_get_pointer(&radio_if_data_subject));
}

// 14.195 MHz USB, RIT offset -120 Hz, memory channel 7, tone 8
constexpr const char *kIf = "IF00014195000     -012000007020000080";

// The screen shows a touched value at once. A radio that refuses it sends the same IF as before, and only that sets it
// right again
void test_an_equal_if_reaches_the_screens() {
    parse_cat_command(kIf);
    check(s_if_posts == 1, "the first IF");
    check(told().mode == 2 && told().vfo_frequency == 14'195'000 && !told().rit_on, "its mode and frequency");
    check(told().rit_xit_frequency == -120 && told().memory_channel == 7 && told().tone_number == 8, "its numbers");
    parse_cat_command(kIf);
    check(s_if_posts == 2, "an equal IF is not told to the screens");
}
}  // namespace

int main() {
    lv_init();
    if (radio_subjects_init() != ESP_OK) return 1;
    test_an_equal_if_reaches_the_screens();
    std::printf(s_failures == 0 ? "all good\n" : "%d failures\n", s_failures);
    return s_failures == 0 ? 0 : 1;
}

// ---- What the firmware has in place of these

bool radio_subject_set_int_async(lv_subject_t *subject, int32_t value) {
    lv_subject_set_int(subject, value);
    return true;
}
bool radio_subject_set_pointer_async(lv_subject_t *subject, const void *data, size_t size) {
    s_if_posts += subject == &radio_if_data_subject;
    std::memcpy(const_cast<void *>(lv_subject_get_pointer(subject)), data, size);
    lv_subject_notify(subject);
    return true;
}
bool radio_subject_set_pointer_async_wait(lv_subject_t *subject, const void *data, size_t size, uint32_t) {
    return radio_subject_set_pointer_async(subject, data, size);
}
esp_err_t uart_write_message(const char *) { return ESP_OK; }
esp_err_t uart_write_raw(const char *, size_t) { return ESP_OK; }
bool uart_is_ready(void) { return true; }
void cat_polling_update_ai_mode(cat_ai_mode_t) {}
esp_err_t cat_polling_request_memory_channel(uint16_t) { return ESP_OK; }
void macro_library_post_reply(const radio::MacroReply &) {}
void lcd_set_backlight_level(uint8_t) {}
void lcd_set_backlight_enabled(bool) {}
uint8_t lcd_get_backlight_level(void) { return 0; }
