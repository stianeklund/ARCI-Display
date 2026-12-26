// What the frequency field draws again after small changes, and what it does when it is touched.
#include <cstdio>

#include "main_screen/field.h"
#include "screen.h"

namespace {

using ui::RadioState;


// The most one digit may cost: its cell and the overshoot below the line
constexpr uint64_t cell_pixels(ui::DigitFont font) {
    const float em = ui::digit_em(font) * ui::kScale;
    return static_cast<uint64_t>((em * 0.5f + 1) * (ui::digit_height(font) * ui::kScale + 4));
}
constexpr uint64_t kMainCell = cell_pixels(ui::DigitFont::Main);
constexpr uint64_t kSecondCell = cell_pixels(ui::DigitFont::Second);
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

}  // namespace

int main() {
    start_display();
    lv_obj_t *screen = ui::create_screen();
    lv_screen_load(screen);

    int opened = 0;
    ui::Field field;
    field.create(screen, ui::KeyNamesShown::Press, {.open_bands = {[](void *count) { ++*static_cast<int *>(count); }, &opened}, .shift_key = {}});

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
    data.step_digit = 0;
    step(field, "step mark to the next digit", data, kMainCell / 5, 2);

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

    std::printf("%s\n", failures == 0 ? "All good" : "There are failures");
    return failures == 0 ? 0 : 1;
}
