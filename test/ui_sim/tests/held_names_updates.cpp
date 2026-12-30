// The bottom line, two lines of names for the F-keys, and SPLIT, RIT and XIT beside the second frequency: what a change
// draws again, and that nothing old is left.
#include <cstdio>
#include <functional>
#include <string>

#include "screen.h"
#include "states.h"

namespace {

using namespace ui;

int failures = 0;

void check(bool good, const std::string &step, const char *what) {
    if (good) return;
    failures++;
    std::printf("FAILED  %s: %s\n", step.c_str(), what);
}

struct Screen {
    MainScreen screen;
    MainScreenState state = main_screen_state("Antenna_key_Names_held_SSB_receive");
};

constexpr uint64_t square(float width, float height) { return static_cast<uint64_t>(width * height * kScale * kScale); }

void step(Screen &shown, const std::string &name, uint64_t most_pixels, const std::function<void(MainScreenState &)> &change) {
    change(shown.state);
    shown.state.field.shifts = shown.state.bottom.shifts;
    sim_reset_stats();
    show_main_screen(shown.screen, shown.state);
    sim_refresh_us();
    std::printf("%-44s %6llu pixels %2u areas\n", name.c_str(), static_cast<unsigned long long>(sim_stats.pixels),
                static_cast<unsigned>(sim_stats.areas));
    check(sim_stats.pixels > 0, name, "nothing is drawn again");
    check(sim_stats.pixels <= most_pixels, name, "too much is drawn again");
    const auto updated = picture();
    lv_obj_invalidate(lv_screen_active());
    sim_refresh_us();
    check(updated == picture(), name, "something old is left");
    sim_reset_stats();
    show_main_screen(shown.screen, shown.state);
    sim_refresh_us();
    check(sim_stats.pixels == 0, name, "the same data is drawn again");
}

void check_shifts(Screen &shown) {
    const uint64_t offset = square(80, 26), word = square(60, 40);
    const auto shift = [&](const std::string &name, uint64_t most, const std::function<void(ShiftValues &)> &change) {
        step(shown, name, most, [&](MainScreenState &s) { change(s.bottom.shifts); });
    };
    shift("SPLIT on", word + offset + square(50, 50), [](ShiftValues &s) { s.split = true, s.split_offset = "+198"; });
    shift("Another split", offset, [](ShiftValues &s) { s.split_offset = "+199"; });
    shift("The widest split", offset, [](ShiftValues &s) { s.split_offset = "\u221235.9M"; });
    shift("RIT on: XIT moves", 2 * word + 2 * offset, [](ShiftValues &s) { s.rit = true, s.offset = "+0.12"; });
    shift("RIT turned", 2 * word + 2 * offset, [](ShiftValues &s) { s.offset = "+0.13"; });
    shift("RIT turned the other way", 2 * word + 2 * offset, [](ShiftValues &s) { s.offset = "\u22129.99"; });
    shift("XIT on too: one offset for both", 2 * word + 2 * offset, [](ShiftValues &s) { s.xit = true; });
    shift("RIT off", word, [](ShiftValues &s) { s.rit = false; });
    shift("XIT is not known", word + offset, [](ShiftValues &s) { s.xit.reset(); });
    shift("SPLIT off", word + offset + square(50, 50), [](ShiftValues &s) { s.split = false; });
}

void check_line(Screen &shown) {
    const uint64_t field = square(170, 34);
    step(shown, "Mode", field, [](MainScreenState &s) { s.bottom.mode = "FSK-R"; });
    step(shown, "DATA on", field, [](MainScreenState &s) { s.bottom.data_on = true; });
    step(shown, "DATA off", field, [](MainScreenState &s) { s.bottom.data_on = false; });
    step(shown, "Band", field, [](MainScreenState &s) { s.bottom.band = "160 m"; });
    step(shown, "AGC", field, [](MainScreenState &s) { s.bottom.agc = "FAST"; });
    step(shown, "No AGC in this mode", field, [](MainScreenState &s) { s.bottom.agc_available = false; });
    for (const char *antenna : {"WWWWWWWWWWWWWWWWWWWWWW", "\u00C5s\u00E5ne \u00D8vre \u00E6\u00F8\u00E5", "2"}) {
        step(shown, "Antenna on the touch key", 2 * field, [&](MainScreenState &s) { s.bottom.antenna = antenna; });
    }
    step(shown, "The antenna is only shown", square(300, 52) + field, [](MainScreenState &s) { s.bottom.antenna_touch = AntennaTouch::ShowOnly; });
    for (const char *antenna : {"iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii", "Kortb\u00f8lge \u00d8stfold", "2"}) {
        step(shown, "Antenna that is only shown", square(260, 34),  // A name alone may be 250 wide
             [&](MainScreenState &s) { s.bottom.antenna = antenna; });
    }
}

void check_names(Screen &shown) {
    const uint64_t name = square(140, 30);
    step(shown, "Long name of F2", name, [](MainScreenState &s) { s.key_names.pressed[1] = "CQ CONTEST WWWWWWWWWW"; });
    step(shown, "The highest letters", name, [](MainScreenState &s) { s.key_names.pressed[1] = "\u00C5S\u00C5NE \u00C7j"; });
    step(shown, "Long name of F2 held", name, [](MainScreenState &s) { s.key_names.held[1] = "WWWWWWWWWW \u00c6\u00d8\u00c5"; });
    step(shown, "Nothing on F2", 2 * name, [](MainScreenState &s) { s.key_names.pressed[1] = s.key_names.held[1] = nullptr; });
}

void check_message(Screen &shown) {
    const auto before = picture();
    sim_reset_stats();
    shown.screen.show_message("A MESSAGE THAT IS MUCH TOO LONG FOR THIS PLACE");
    sim_refresh_us();
    check(sim_stats.pixels <= square(420, 30), "Message", "too much is drawn again");
    check(picture() != before, "Message", "is not shown");
    sim_run(1500);
    check(picture() == before, "Message", "is still there, or left something");
}

}  // namespace

int main() {
    start_display();
    {
        Screen shown;
        lv_screen_load(shown.screen.create({}));
        show_main_screen(shown.screen, shown.state);
        sim_refresh_us();
        check_shifts(shown);
        check_line(shown);
        check_names(shown);
        check_message(shown);
        lv_screen_load(create_screen());
    }
    std::printf(failures == 0 ? "all good\n" : "%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
