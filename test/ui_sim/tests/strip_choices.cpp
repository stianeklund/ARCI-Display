// The strips with choices: which key answers to a finger that comes, stays or slides, the 400 ms without touch, and what
// opening, changing and closing draw. That the keys stand where the design has them is checked in main_screen.cpp.
#include "main_screen/strip_choices.h"

#include <cstdlib>
#include <map>

#include "main_screen/layout.h"
#include "strip_test.h"

namespace {
using namespace ui;
using main_layout::kBottomRowY;

constexpr Rect kStrip = {0, kBottomRowY, kWidth, kHeight - kBottomRowY};

struct Choice {
    const char *name;
    StripData data;
};
std::vector<Choice> choices() {
    return {{"MODE", mode_strip(1, false)},     {"MODE without DATA", mode_strip(2, {})}, {"AGC", agc_strip(0)},
            {"NR", noise_reduction_strip(1)},   {"NB", noise_blanker_strip(1)},           {"BAND", band_strip(5)},
            {"ANT 1 and 2", connector_strip(0)}, {"FREQ", frequency_strip()}};
}

bool exists(const StripOption &option) { return option.label != nullptr; }

std::vector<int> options_of(const StripData &data) {
    std::vector<int> result;
    for (int i = 0; i < StripData::kMaxOptions; i++) {
        if (exists(data.options[i])) result.push_back(i);
    }
    if (exists(data.extra)) result.push_back(StripData::kExtra);
    return result;
}

void show_strip(MainScreen &screen, const StripData &data) {
    screen.show_strip(data);
    sim_refresh_us();
}

void open(MainScreen &screen, const StripData &data) {
    show_strip(screen, {});
    show_strip(screen, data);
    sim_run(500);
    s_pressed.clear();
}

std::string answer_of(int option) { return std::to_string(option) + " "; }

unsigned drawn_pixels(MainScreen &screen, const StripData &data, const std::string &what) {
    s_invalidated.clear();
    sim_reset_stats();
    screen.show_strip(data);
    for (const lv_area_t &area : s_invalidated) check(inside(area, kStrip), what + " draws outside the strip");
    sim_refresh_us();
    const auto pixels = static_cast<unsigned>(sim_stats.pixels);
    s_invalidated.clear();
    screen.show_strip(data);
    check(s_invalidated.empty(), what + ": equal data is drawn again");
    return pixels;
}

// The middle of every key, found with the finger
std::map<int, Point> keys_of(MainScreen &screen, const Choice &choice) {
    struct Sum {
        float x = 0, y = 0;
        int count = 0;
    };
    std::map<int, Sum> sums;
    open(screen, choice.data);
    for (const float y : {380.0f, 400.0f, 415.0f, 435.0f, 450.0f, 470.0f}) {
        for (float x = 2; x < kWidth - 114; x += 6) {
            const std::string answer = tap({x, y});
            if (answer.empty()) continue;
            check(answer == answer_of(std::atoi(answer.c_str())), std::string(choice.name) + " answers with " + answer);
            Sum &sum = sums[std::atoi(answer.c_str())];
            sum = {sum.x + x, sum.y + y, sum.count + 1};
        }
    }
    std::map<int, Point> keys;
    for (const auto &[option, sum] : sums) keys[option] = {sum.x / sum.count, sum.y / sum.count};
    std::vector<int> found;
    for (const auto &key : keys) found.push_back(key.first);
    check(found == options_of(choice.data), std::string(choice.name) + ": not every key answers");
    return keys;
}

// ---- Touch

void check_finger(MainScreen &screen, const Choice &choice) {
    const std::map<int, Point> keys = keys_of(screen, choice);
    const auto slide = [](Point from, Point to) {
        s_pressed.clear();
        finger(true, from);
        finger(true, to);
        finger(true, to, 600);
        finger(false, to);
        return s_pressed;
    };
    for (const auto &[option, at] : keys) {
        const std::string key = std::string(choice.name) + " " + std::to_string(option), answer = answer_of(option);
        s_pressed.clear();
        finger(true, at, 40);
        check(s_pressed == answer, key + " does not answer when the finger is put down");
        finger(true, at, 3000);
        finger(false, at);
        check(s_pressed == answer, key + " repeats while it is held");

        check(slide({at.x, 240}, at).empty(), key + " answers to a finger from the frequency");
        check(slide({kWidth - 113, kBottomRowY + 1}, at).empty(), key + " answers to a finger from beside it");
        check(slide(at, {at.x, 300}) == answer, key + " and the way off it do more than the key");
        check(slide({kWidth - 50, 444}, at) == "CLOSE ", key + " answers to a finger from CLOSE");
        for (const auto &[other, there] : keys) {
            if (other != option) check(slide(there, at) == answer_of(other), key + " answers to a finger from key " + std::to_string(other));
        }

        show_strip(screen, {});
        show_strip(screen, choice.data);
        check(tap(at).empty(), key + " answers at once after opening");
        sim_run(180);
        check(tap(at).empty(), key + " answers 320 ms after opening");  // Two times 70 ms
        check(tap(at) == answer, key + " does not answer 460 ms after opening");
    }
}

void check_other_keys(MainScreen &screen) {
    const Point left = {30, 390};
    open(screen, band_strip(5));
    show_strip(screen, frequency_strip());
    check(tap(left).empty(), "typing answers at once after TYPE");
    sim_run(400);
    check(tap(left) == "0 ", "typing does not answer later");

    // The console changes the mode while the strip is open: DATA goes, and the others move
    open(screen, mode_strip(1, false));
    show_strip(screen, mode_strip(2, {}));
    check(tap(left).empty(), "the modes answer at once although they have moved");
    sim_run(400);
    show_strip(screen, mode_strip(0, {}));
    check(tap(left) == "0 ", "another chosen mode makes the strip ignore touch");
}

void check_not_available(MainScreen &screen) {
    const std::map<int, Point> keys = keys_of(screen, {"MODE", mode_strip(1, false)});
    StripData data = mode_strip(1, false);
    data.options[4].available = data.options[1].available = false;
    std::printf("Two options that are not available any more draw %u\n", drawn_pixels(screen, data, "not available"));
    for (const int option : {4, 1, 5}) {
        check(tap(keys.at(option)) == answer_of(option), "no answer, so no reason, from option " + std::to_string(option));
    }
}

void check_typed_characters() {
    const StripData data = frequency_strip();
    std::string typed;
    for (int i = 0; i < StripData::kMaxOptions; i++) {
        if (const char character = typed_character(i); character != 0) {
            typed += character;
            check(std::string(1, character) == data.options[i].label, "a key types something else than it says");
        }
    }
    check(typed == "1234567890.", "the keys type " + typed);
    check(std::string("BKSP") == data.options[kDeleteKey].label && std::string("SET") == data.options[kSetKey].label, "BKSP or SET");
    check(typed_character(-1) == 0 && typed_character(StripData::kExtra) == 0, "no key types something");
}

// ---- Drawing

void check_drawing(MainScreen &screen) {
    const unsigned all = kScreenWidthPx * (kScreenHeightPx - px(kBottomRowY));
    std::printf("%-20s %8s %8s %8s\n", "pixels", "open", "change", "close");
    for (const Choice &choice : choices()) {
        const std::string name = choice.name;
        show_strip(screen, {});
        const unsigned opened = drawn_pixels(screen, choice.data, "opening " + name);

        // The first option instead of the one that is on, or the last one when that is the first
        StripData other = choice.data;
        for (StripOption &option : other.options) option.chosen = false;
        const std::vector<int> options = options_of(choice.data);
        const int next = choice.data.options[0].chosen ? 2 : 0;
        other.options[next].chosen = true;
        const unsigned changed = drawn_pixels(screen, other, "changing " + name);
        const unsigned closed = drawn_pixels(screen, {}, "closing " + name);
        std::printf("%-20s %8u %8u %8u\n", name.c_str(), opened, changed, closed);
        check(opened == all && closed == all, name + " does not draw the strip once");
        check(changed <= all * 2 / 5, name + " draws too much for another option");
    }
    show_strip(screen, mode_strip(1, false));
    std::printf("DATA %u\n", drawn_pixels(screen, mode_strip(1, true), "DATA"));
    std::printf("DATA goes, and the modes move %u\n", drawn_pixels(screen, mode_strip(2, {}), "a mode without DATA"));
    show_strip(screen, band_strip(5));
    std::printf("From BAND to FREQ %u\n", drawn_pixels(screen, frequency_strip(), "TYPE"));
    show_strip(screen, {});
}

// ---- The typed frequency

std::vector<uint16_t> typed_picture(MainScreen &screen, const char *text) {
    FieldData data = field_state("Type_a_frequency");
    data.typed = text;
    sim_reset_stats();
    screen.show_field(data);
    sim_refresh_us();
    return picture();
}

void check_typing(MainScreen &screen) {
    // Character by character, the longest that can be typed, and back. Each result as if it came at once
    const std::string longest = "144.200.000";
    show(screen, "Type_a_frequency_empty");
    std::printf("Typing %s draws", longest.c_str());
    std::vector<std::vector<uint16_t>> pictures;
    for (size_t length = 0; length <= longest.size(); length++) {
        pictures.push_back(typed_picture(screen, longest.substr(0, length).c_str()));
        std::printf(" %u", static_cast<unsigned>(sim_stats.pixels));
    }
    std::printf(" pixels\n");
    for (size_t length = longest.size(); length-- > 0;) {
        check(typed_picture(screen, longest.substr(0, length).c_str()) == pictures[length], "DEL leaves something behind");
    }
    show(screen, "SSB_receive");
    show(screen, "Type_a_frequency_empty");
    check(typed_picture(screen, longest.c_str()) == pictures.back(), "a long frequency looks different when it comes at once");

    // The A beside it stays whole
    const auto digits_end = [&](const std::vector<uint16_t> &shown) {
        const int row = px(210), blue = lv_color_to_u16(color::kMeasure);
        int x = 0;
        while (x < kScreenWidthPx && shown[row * kScreenWidthPx + x] != blue) x++;
        return x;
    };
    check(digits_end(pictures.back()) == digits_end(pictures.front()), "a ninth digit covers the A");
}

}  // namespace

int main() {
    start_counted_display();
    {
        MainScreen screen;
        lv_screen_load(screen.create(kActions));
        show(screen, "Choose_tuner");  // So the rest of the screen knows that a strip is open
        for (const Choice &choice : choices()) check_finger(screen, choice);
        check_other_keys(screen);
        check_not_available(screen);
        check_typed_characters();
        check_drawing(screen);
        check_typing(screen);
        lv_screen_load(create_screen());
    }
    std::printf("%s\n", s_failures == 0 ? "ok" : "There are failures");
    return s_failures == 0 ? 0 : 1;
}
