// The strip on the main screen: what is drawn when it opens, changes and closes, when it ignores touch, and that TUNE
// answers only to a finger that is put down on it and lifted from it.
#include "main_screen/strip.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "main_screen/layout.h"
#include "screen.h"
#include "states.h"

namespace {
using namespace ui;
using main_layout::kBottomRowY;

constexpr int kOut = 0, kIn = 1, kTune = 2;
constexpr float kOptionY = kBottomRowY + 57;
constexpr Point kClose = {kWidth - 50, kBottomRowY + 76};

int s_failures = 0;
std::vector<lv_area_t> s_invalidated;
std::string s_pressed;
MetersAtTop s_meters = MetersAtTop::Three;

void check(bool good, const std::string &what) {
    if (good) return;
    std::printf("FAILED: %s\n", what.c_str());
    s_failures++;
}

const MainScreen::Actions kActions = {
    .function_key = {[](void *, FunctionKey) { s_pressed += "word "; }, nullptr},
    .bottom_key = {[](void *, BottomKey) { s_pressed += "field "; }, nullptr},
    .open_filter = {[](void *) { s_pressed += "filter "; }, nullptr},
    .open_settings = {[](void *) { s_pressed += "settings "; }, nullptr},
    .open_bands = {[](void *) { s_pressed += "bands "; }, nullptr},
    .choose = {[](void *, int option) { s_pressed += std::to_string(option) + " "; }, nullptr},
    .close_strip = {[](void *) { s_pressed += "CLOSE "; }, nullptr},
};

float option_width() { return (kWidth - 112 - 14 - 16 - 18 - 12) / 3; }
Point option(int number) {
    return {16 + (option_width() + 6) * number + (number == kTune ? 18 : 0) + option_width() / 2, kOptionY};
}

void finger(bool down, Point at, uint32_t ms = 70) {
    sim_touch(down, px(at.x), px(at.y));
    sim_run(ms);
}

std::string tap(Point at) {
    s_pressed.clear();
    finger(true, at);
    finger(false, at);
    return s_pressed;
}

void show_values(MainScreen &screen, const char *state) {
    show_main_screen(screen, (s_meters == MetersAtTop::OneLarge ? std::string("Large_") + state : state).c_str());
}

void show(MainScreen &screen, const char *state) {
    show_values(screen, state);
    sim_refresh_us();
}

void open(MainScreen &screen) {
    show(screen, "SSB_receive");
    show(screen, "Choose_tuner");
    sim_run(500);
    s_pressed.clear();
}

// ---- Drawing

bool inside(const lv_area_t &area, const Rect &limit) {
    const lv_area_t all = to_px(limit);
    return area.x1 >= all.x1 && area.y1 >= all.y1 && area.x2 <= all.x2 && area.y2 <= all.y2;
}

void check_drawing(MainScreen &screen) {
    constexpr Rect kStrip = {0, kBottomRowY, kWidth, kHeight - kBottomRowY};
    constexpr Rect kWords = {0, main_layout::kWordsTouchY, kWidth, main_layout::kTopPanelHeight - main_layout::kWordsTouchY};
    const uint32_t strip_pixels = kScreenWidthPx * (kScreenHeightPx - px(kBottomRowY));

    for (const auto &[from, to] : {std::pair{"SSB_receive", "Choose_tuner"}, std::pair{"Choose_tuner", "SSB_receive"}}) {
        show(screen, from);
        s_invalidated.clear();
        sim_reset_stats();
        show_values(screen, to);
        for (const lv_area_t &area : s_invalidated) {
            check(inside(area, kStrip) || inside(area, kWords), std::string(to) + " draws outside the strip and the words");
        }
        sim_refresh_us();
        std::printf("%s after %s draws %u pixels, %u without the triangles of the words\n", to, from,
                    static_cast<unsigned>(sim_stats.pixels), static_cast<unsigned>(strip_pixels));
        check(sim_stats.pixels >= strip_pixels && sim_stats.pixels < strip_pixels * 12 / 10, std::string(to) + " draws too much");

        s_invalidated.clear();
        show_values(screen, to);
        check(s_invalidated.empty(), std::string(to) + ": equal data is drawn again");
    }

    show(screen, "Choose_tuner");
    s_invalidated.clear();
    screen.show_strip(strip_state("Choose_tuner_out"));
    check(s_invalidated.size() == 2, "OUT instead of IN must draw two options");
    for (const lv_area_t &area : s_invalidated) {
        check(inside(area, {16, kBottomRowY + 23, 2 * option_width() + 6, 68}), "OUT instead of IN draws more than two options");
    }
    sim_refresh_us();
    s_invalidated.clear();
    screen.ignore_strip_touch();
    sim_run(500);
    check(s_invalidated.empty(), "ignoring touch draws something");
}

// ---- Touch

void check_guard(MainScreen &screen) {
    const std::vector<std::pair<Point, std::string>> places = {
        {option(kOut), "0 "}, {option(kIn), "1 "}, {option(kTune), "2 "}, {kClose, "CLOSE "}};
    for (const auto &[at, answer] : places) {
        show(screen, "SSB_receive");
        sim_run(500);
        show(screen, "Choose_tuner");
        check(tap(at).empty(), answer + "answers at once after opening");  // Two times 70 ms
        check(tap(at).empty(), answer + "answers 200 ms after opening");
        sim_run(170);  // 450 ms
        check(tap(at) == answer, answer + "does not answer 450 ms after opening");
        check(tap(at) == answer, answer + "does not answer again");

        // The finger comes too early and stays
        show(screen, "SSB_receive");
        show(screen, "Choose_tuner");
        s_pressed.clear();
        finger(true, at, 1500);
        finger(false, at);
        check(s_pressed.empty(), answer + "answers to a finger from before the end of the 400 ms");

        // The finger is there before the strip
        show(screen, "SSB_receive");
        sim_run(500);
        finger(true, at);
        show(screen, "Choose_tuner");
        s_pressed.clear();
        sim_run(1500);
        finger(false, at);
        check(s_pressed.empty(), answer + "answers to a finger from before the strip");
        check(tap(at) == answer, answer + "does not answer to the next finger");
    }

    // From the word that opens it, down to TUNE
    show(screen, "SSB_receive");
    sim_run(500);
    const Point word = {main_layout::column_x(2) + 40, 125};
    finger(true, word);
    show(screen, "Choose_tuner");
    s_pressed.clear();
    finger(true, option(kTune), 1000);
    finger(false, option(kTune));
    check(s_pressed.empty(), "a finger that slides from the word to TUNE does something");

    // Behind a strip that closes
    const Point mode = {main_layout::column_x(0) + 40, kOptionY - 20};
    open(screen);
    show(screen, "SSB_receive");
    check(tap(mode).empty(), "the keys behind the strip answer at once");
    sim_run(400);
    check(tap(mode) == "field ", "the keys behind the strip do not answer later");
}

void check_places(MainScreen &screen) {
    open(screen);
    for (float x = 1; x < kWidth; x += 3) {
        for (const float y : {366.5f, 367.5f, 369.0f, 400.0f, 478.0f}) {
            const std::string answer = tap({x, y});
            check(answer.find_first_not_of("012CLOSE ") == std::string::npos, "through the strip at " + std::to_string(x) + ": " + answer);
        }
    }
    for (const float x : {main_layout::column_x(0) + 40, main_layout::column_x(2) + 40}) {
        check(tap({x, 125}).empty(), "a function word answers behind a strip");
    }
    check(tap({kWidth / 2, 220}).empty(), "the frequency answers behind a strip");
    for (float x = 1; x < kWidth; x += 9) check(tap({x, 50}).empty(), "the top answers behind a strip at " + std::to_string(x));
}

void check_tune(MainScreen &screen) {
    const Point tune = option(kTune), out = option(kOut), gap = {tune.x - option_width() / 2 - 9, kOptionY};
    open(screen);
    finger(true, tune, 3000);
    check(s_pressed.empty(), "TUNE answers before the finger is lifted, or repeats");
    finger(false, tune, 1000);
    check(s_pressed == "2 ", "a held TUNE gives \"" + s_pressed + "\"");

    const auto slide = [&](std::initializer_list<Point> way) {
        s_pressed.clear();
        for (const Point at : way) finger(true, at);
        finger(false, *(way.end() - 1));
        return s_pressed;
    };
    check(slide({tune, {tune.x, 300}}).empty(), "TUNE answers although the finger slid off");
    check(slide({tune, kClose}).empty(), "a finger from TUNE to CLOSE does something");
    check(slide({tune, out}).empty(), "a finger from TUNE to OUT does something");
    check(slide({tune, out, tune}).empty(), "TUNE answers to a finger that slid off and came back");
    check(slide({gap, tune}).empty(), "TUNE answers to a finger from beside it");
    check(slide({{tune.x, 300}, tune}).empty(), "TUNE answers to a finger from the field");
    check(slide({out, tune}) == "0 ", "a finger from OUT to TUNE does more than OUT");
    check(slide({kClose, tune}) == "CLOSE ", "a finger from CLOSE to TUNE does more than CLOSE");
    check(slide({tune}) == "2 ", "TUNE does not answer any more");

    s_pressed.clear();
    finger(true, tune);
    show(screen, "SSB_receive");
    sim_run(1000);
    finger(false, tune);
    check(s_pressed.empty(), "TUNE answers after the strip has closed under the finger");

    for (const uint32_t ms : {0, 5, 40, 1000}) {  // Also lifted before LVGL looks at the touch again
        open(screen);
        finger(true, tune);
        screen.ignore_strip_touch();
        if (ms > 0) sim_run(ms);
        finger(false, tune);
        check(s_pressed.empty(), "TUNE answers " + std::to_string(ms) + " ms after touch is ignored again");
    }
}

}  // namespace

int main() {
    lv_display_t *display = start_display();
    lv_display_add_event_cb(
        display, [](lv_event_t *event) { s_invalidated.push_back(*static_cast<lv_area_t *>(lv_event_get_param(event))); },
        LV_EVENT_INVALIDATE_AREA, nullptr);
    {
        MainScreen screen;
        lv_screen_load(screen.create(kActions));
        sim_refresh_us();
        for (const MetersAtTop meters : {MetersAtTop::Three, MetersAtTop::OneLarge}) {
            s_meters = meters;
            check_drawing(screen);
            check_guard(screen);
            check_places(screen);
            check_tune(screen);
        }
        std::printf("%zu bytes for the strip\n", sizeof(Strip));
        lv_screen_load(create_screen());
    }
    std::printf("%s\n", s_failures == 0 ? "ok" : "There are failures");
    return s_failures == 0 ? 0 : 1;
}
