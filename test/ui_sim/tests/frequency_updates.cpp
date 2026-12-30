// What the frequency field draws again after small changes, and what it does when it is touched.
#include <cstdio>

#include "main_screen/field.h"
#include "screen.h"

namespace {

using ui::RadioState;


// The most one digit may cost: its cell and the overshoot below the line
constexpr uint64_t cell_pixels(ui::DigitFont font) {
    const float em = ui::digit_em(font) * ui::kScale;
    return static_cast<uint64_t>((em * ui::kDigitEm + 1) * (ui::digit_height(font) * ui::kScale + 4));
}
constexpr uint64_t kMainCell = cell_pixels(ui::DigitFont::Main);
constexpr uint64_t kSecondCell = cell_pixels(ui::DigitFont::Second);
constexpr uint64_t kTopCell = cell_pixels(ui::DigitFont::Top);
constexpr uint64_t kSmallCell = cell_pixels(ui::DigitFont::Small);
constexpr uint64_t kLockPixels = static_cast<uint64_t>(29 * ui::kScale * (29 * ui::kScale));
constexpr uint64_t kNoLimit = ~0ull;

int failures = 0;

void check(bool good, const char *step, const char *what) {
    if (good) return;
    failures++;
    std::printf("FAILED  %s: %s\n", step, what);
}

// Shows the data, checks the cost of everything since the last step, and checks that nothing old is left on the screen
void step(ui::Field &field, const char *name, const ui::FieldData &data, uint64_t most_pixels, uint32_t most_areas) {
    field.show(data);
    sim_refresh_us();
    const sim_stats_t cost = sim_stats;
    std::printf("%-42s %6llu pixels %2u areas %3u draw tasks\n", name, static_cast<unsigned long long>(cost.pixels),
                static_cast<unsigned>(cost.areas), static_cast<unsigned>(cost.tasks));
    check(cost.pixels <= most_pixels, name, "too many pixels");
    check(cost.areas <= most_areas, name, "too many areas");

    const auto changed = picture();
    lv_obj_invalidate(lv_screen_active());
    sim_refresh_us();
    check(changed == picture(), name, "the picture differs from a complete redraw");

    sim_reset_stats();
    field.show(data);
    sim_refresh_us();
    check(sim_stats.pixels == 0, name, "the same data draws again");
    sim_reset_stats();
}

void tap(float x, float y) {
    sim_touch(true, ui::px(x), ui::px(y));
    sim_run(60);
    sim_touch(false, ui::px(x), ui::px(y));
    sim_run(60);
}

// Nothing of the field is left of the margin, where a ninth digit would push the row
bool left_of_margin_is_black() {
    const auto all = picture();
    for (int y = 0; y < ui::kScreenHeightPx; y++) {
        for (int x = 0; x < ui::px(ui::main_layout::kMargin) - 1; x++) {
            if (all[static_cast<size_t>(y) * ui::kScreenWidthPx + x] != 0) return false;
        }
    }
    return true;
}

// The layout with the received sound below, where both frequencies are small and stand in one row
void test_row() {
    lv_obj_t *screen = ui::create_screen();
    lv_screen_load(screen);
    ui::Field field;
    field.create(screen, ui::KeyNamesShown::Press, ui::Waterfall::Small, ui::MetersAtTop::Three, {.open_bands = {}, .shift_key = {}});
    sim_refresh_us();
    sim_reset_stats();

    ui::FieldData data = {.radio = RadioState::Receive, .main_hz = 14195000, .second_hz = 14200000};
    step(field, "row: first picture", data, kNoLimit, 2);
    data.main_hz = 14195001;
    step(field, "row: 1 Hz digit", data, kSecondCell, 1);
    data.main_hz = 14199990;
    step(field, "row: four digits", data, 4 * kSecondCell, 2);
    data.second_hz = 14200010;
    step(field, "row: second frequency, one digit", data, kSecondCell, 1);
    data.radio = RadioState::Transmit;
    step(field, "row: transmit", data, 2 * kSecondCell, 2);
    data.radio = RadioState::Receive;
    data.shifts.split = true;
    step(field, "row: split", data, 2 * kSecondCell, 2);
    data.locked = true;
    step(field, "row: lock", data, kSecondCell, 1);
    field.show_message("LOCKED");
    step(field, "row: message", data, 14 * kSecondCell, 2);
    field.show_message("");
    step(field, "row: no message", data, 14 * kSecondCell, 2);

    data.main_hz = 999999999;  // Nine digits push the square to the right
    step(field, "row: nine digits", data, kNoLimit, 3);
    check(left_of_margin_is_black(), "row: nine digits", "starts left of the margin");
    data.second_hz = 888888888;
    step(field, "row: two of nine digits, locked", data, kNoLimit, 4);
    check(left_of_margin_is_black(), "row: two of nine digits", "starts left of the margin");
    data.locked = false;
    step(field, "row: unlocked between them", data, kSecondCell, 1);
    data.main_hz = 14195000;
    data.second_hz = 14200000;
    step(field, "row: back to eight digits", data, kNoLimit, 5);

    data.memory_channel = 119;
    data.memory_name = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
    step(field, "row: memory channel with a long name", data, kNoLimit, 5);
    field.show_message("OUT OF RANGE");
    step(field, "row: message over the name", data, kNoLimit, 3);
    field.show_message("A MESSAGE THAT IS MUCH TOO LONG FOR THIS PLACE IN THE ROW");
    step(field, "row: long message", data, kNoLimit, 3);
    field.show_message("");
    data.memory_channel = -1;
    step(field, "row: back to the VFO", data, kNoLimit, 5);

    data.strip_open = true;
    for (const char *typed : {"", "1", "14.195.678", "123.456.789", "12"}) {
        data.typed = typed;
        step(field, "row: typing", data, kNoLimit, 5);
        check(left_of_margin_is_black(), "row: typing", "starts left of the margin");
    }
    data.typed = nullptr;
    data.strip_open = false;
    step(field, "row: typing ends", data, kNoLimit, 5);
    data.radio = RadioState::Off;
    step(field, "row: radio off", data, kNoLimit, 5);
    lv_screen_load(ui::create_screen());
}

// The frequency at the top, over the panel. The top panel is told what the field takes of it, and tells back that a
// value is being turned
void test_top(ui::MetersAtTop meters) {
    lv_obj_t *screen = ui::create_screen();
    lv_screen_load(screen);
    ui::Field field;
    int filter = 0, bands = 0;
    const auto count = [](void *to) { ++*static_cast<int *>(to); };
    field.create(screen, ui::KeyNamesShown::Press, ui::Waterfall::Large, meters,
                 {.open_bands = {count, &bands}, .open_filter = {count, &filter}, .shift_key = {}});
    sim_refresh_us();
    sim_reset_stats();

    const bool large = meters == ui::MetersAtTop::OneLarge;
    const uint64_t cell = large ? kSecondCell : kTopCell;
    ui::FieldData data = {.radio = RadioState::Receive, .main_hz = 14195000, .second_hz = 14200000};
    step(field, "top: first picture", data, kNoLimit, 2);
    data.main_hz = 14195001;
    step(field, "top: 1 Hz digit", data, cell, 1);
    data.main_hz = 14199990;
    step(field, "top: four digits", data, 4 * cell, 2);
    data.second_hz = 14200010;
    step(field, "top: second frequency, one digit", data, kSmallCell, 1);
    check(field.takes().second && !field.takes().message, "top: takes", "not the place of the second frequency alone");
    data.second_shown = false;
    step(field, "top: without the second", data, kNoLimit, 5);
    check(!field.takes().second, "top: takes", "the place is not free");
    data.second_shown = true;
    step(field, "top: with the second", data, kNoLimit, 5);

    data.shifts.split = true;
    data.radio = RadioState::Transmit;
    step(field, "top: split transmit", data, kNoLimit, 5);
    check(field.takes().second != large, "top: takes on transmit", "wrong for the second frequency");
    data.radio = RadioState::Receive;
    step(field, "top: split receive", data, kNoLimit, 5);

    field.set_value_shown(true);
    step(field, "top: a value takes the place", data, kNoLimit, 5);
    data.second_hz = 14200020;
    step(field, "top: second frequency behind it", data, 0, 0);
    field.set_value_shown(false);
    step(field, "top: the value goes", data, kNoLimit, 5);

    data.locked = true;
    step(field, "top: lock", data, kLockPixels, 1);
    field.show_message("LOCKED");
    step(field, "top: message", data, kNoLimit, 5);
    check(field.takes().message, "top: takes", "not the message");
    field.show_message("");
    step(field, "top: no message", data, kNoLimit, 5);
    data.main_hz = 999999999;  // Nine digits come up to the square, which gets smaller where it must
    step(field, "top: nine digits, locked", data, kNoLimit, 5);
    data.locked = false;
    step(field, "top: unlocked", data, cell, 2);
    data.main_hz = 14195000;
    step(field, "top: back to eight digits", data, kNoLimit, 5);

    data.memory_channel = 119;
    data.memory_name = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
    step(field, "top: memory channel with a long name", data, kNoLimit, 5);
    field.show_message("OUT OF RANGE");
    step(field, "top: message over the name", data, kNoLimit, 5);
    field.show_message("");
    data.memory_channel = -1;
    step(field, "top: back to the VFO", data, kNoLimit, 5);

    const float x = large ? ui::kWidth - 200 : ui::kWidth / 2 + 100, y = large ? 40 : 90;
    tap(x, y);
    tap(100, 280);
    check(bands == 1 && filter == 1, "top: touch", "the frequency or the sound does not answer");
    data.strip_open = true;
    for (const char *typed : {"", "14.195.678", "123.456.789"}) {
        data.typed = typed;
        step(field, "top: typing", data, kNoLimit, 5);
    }
    tap(x, y);
    tap(100, 280);
    data.typed = nullptr;
    data.strip_open = false;
    data.radio = RadioState::NoLink;
    step(field, "top: link lost", data, kNoLimit, 5);
    tap(x, y);
    tap(100, 280);
    data.radio = RadioState::Off;
    step(field, "top: radio off", data, kNoLimit, 5);
    tap(x, y);
    tap(100, 280);
    check(bands == 1 && filter == 1, "top: touch", "answers behind a strip, without link or with the radio off");
    lv_screen_load(ui::create_screen());
}

}  // namespace

int main() {
    start_display();
    lv_obj_t *screen = ui::create_screen();
    lv_screen_load(screen);

    int opened = 0;
    ui::Field field;
    field.create(screen, ui::KeyNamesShown::Press, ui::Waterfall::Off, ui::MetersAtTop::Three,
                 {.open_bands = {[](void *count) { ++*static_cast<int *>(count); }, &opened}, .shift_key = {}});

    ui::FieldData data = {.radio = RadioState::Receive, .main_hz = 14195000, .second_hz = 14200000};
    step(field, "first picture", data, kNoLimit, 1);

    data.main_hz = 14195001;
    step(field, "1 Hz digit", data, kMainCell, 1);
    data.main_hz = 14195011;
    step(field, "10 Hz digit", data, kMainCell, 1);
    data.main_hz = 14199990;
    step(field, "14.195.011 to 14.199.990", data, 4 * kMainCell, 2);
    data.main_hz = 14200000;
    step(field, "14.199.990 to 14.200.000", data, 5 * kMainCell, 2);
    data.main_hz = 9999990;
    step(field, "14.200.000 to 9.999.990", data, 8 * kMainCell, 4);
    data.main_hz = 10000000;
    step(field, "9.999.990 to 10.000.000", data, 7 * kMainCell, 3);
    data.main_hz = 1;  // 0 is not known, and has another colour
    step(field, "to 0.000.001", data, 3 * kMainCell, 2);
    data.main_hz = 999999999;
    step(field, "to 999.999.999", data, 9 * kMainCell, 3);
    data.main_hz = 14195000;
    step(field, "back to 14.195.000", data, 8 * kMainCell, 4);

    data.second_hz = 14200010;
    step(field, "second frequency, one digit", data, kSecondCell, 1);
    data.second_hz = 14195010;
    step(field, "second frequency, three digits", data, 3 * kSecondCell, 2);

    data.radio = RadioState::Transmit;
    step(field, "transmit", data, kMainCell * 2, 2);
    data.radio = RadioState::Receive;
    data.shifts.split = true;
    step(field, "receive in split", data, kMainCell * 3, 3);
    data.locked = true;
    step(field, "lock", data, kMainCell, 1);
    field.show_message("LOCKED");
    step(field, "message", data, kMainCell, 1);
    data.locked = false;
    step(field, "unlocked behind the message", data, 0, 0);
    data.locked = true;
    field.show_message("A MESSAGE THAT IS MUCH TOO LONG FOR THIS PLACE");
    step(field, "long message", data, 2 * kMainCell, 1);
    field.show_message("");
    data.locked = false;
    step(field, "no message", data, 2 * kMainCell, 1);

    data.memory_channel = 119;
    data.memory_name = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
    step(field, "memory channel with a long name", data, kNoLimit, 5);
    data.memory_name = "RV48";
    step(field, "memory channel with a short name", data, kNoLimit, 1);
    data.main_hz = 14195010;
    step(field, "one digit on a memory channel", data, kMainCell, 1);
    data.memory_channel = -1;
    step(field, "back to the VFO", data, kNoLimit, 5);

    data.typed = "";
    data.strip_open = true;
    step(field, "typing starts", data, kNoLimit, 1);
    data.typed = "1";
    step(field, "typed 1", data, 2 * kMainCell, 1);
    data.typed = "14.195.678";
    step(field, "typed 14.195.678", data, 10 * kMainCell, 1);
    data.typed = "14.195.67";
    step(field, "deleted one", data, 2 * kMainCell, 1);
    data.typed = nullptr;
    data.strip_open = false;
    step(field, "typing ends", data, kNoLimit, 1);

    const float x = ui::kWidth / 2, y = 200;
    sim_touch(true, ui::px(x), ui::px(y));
    sim_run(60);
    check(opened == 1, "touch", "the bands do not open on press");
    sim_run(1000);
    sim_touch(false, ui::px(x), ui::px(y));
    sim_run(60);
    check(opened == 1, "touch", "holding or letting go does something");
    tap(x, 310);
    check(opened == 1, "touch", "the second frequency answers");
    data.locked = true;  // Refused by the caller, who shows why
    field.show(data);
    tap(x, y);
    check(opened == 2, "touch", "no answer when locked");
    data.strip_open = true;
    sim_reset_stats();
    step(field, "a strip opens", data, 0, 0);
    tap(x, y);
    data.strip_open = false;
    data.radio = RadioState::NoLink;
    step(field, "link lost", data, kNoLimit, 5);
    tap(x, y);
    data.radio = RadioState::Off;
    step(field, "radio off", data, kNoLimit, 5);
    tap(x, y);
    check(opened == 2, "touch", "answers behind a strip, without link or with the radio off");
    data = {.radio = RadioState::Receive, .main_hz = 7025300, .second_hz = 7030000};
    step(field, "radio on", data, kNoLimit, 5);
    tap(x, y);
    check(opened == 3, "touch", "no answer after the radio is on again");

    test_row();
    test_top(ui::MetersAtTop::Three);
    test_top(ui::MetersAtTop::OneLarge);

    std::printf("%s\n", failures == 0 ? "All good" : "There are failures");
    return failures == 0 ? 0 : 1;
}
