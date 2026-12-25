// The large filter with the real rules behind it, as the connection to the radio has it: fingers in, commands out.
#pragma once

#include "main_screen/large_filter.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "large_filter_data.h"
#include "main_screen/layout.h"
#include "tests/strip_test.h"

namespace {

using namespace ui;
using main_layout::kBottomRowY;
using radio::FilterControl;
using radio::FilterReadings;
using Data = LargeFilterData;
using Form = Data::Form;

constexpr float kRulerY = kBottomRowY + 60;
constexpr Point kClose = {kWidth - 50, kBottomRowY + 76};
constexpr FilterReadings kSsb = {.cat_mode = 2, .filter = 1, .sh = 9, .sl = 3, .fw_hz = 0, .pitch_hz = 700, .shift_hz = 700,
                                 .notch = 0, .notch_position = 40};
constexpr FilterReadings kCw = {.cat_mode = 3, .filter = 1, .sh = 9, .sl = 3, .fw_hz = 500, .pitch_hz = 700, .shift_hz = 700,
                                .notch = 0, .notch_position = 40};

FilterReadings with(FilterReadings r, int FilterReadings::*field, int value) {
    r.*field = value;
    return r;
}

std::string s_sent;

// Every filter the radio can have, without a notch and with the notch at every place
template <typename Function>
void for_each_filter(Function &&use) {
    constexpr int kWidths[] = {50, 80, 100, 150, 200, 250, 300, 400, 500, 600, 1000, 1500, 2000, 2500};
    constexpr int kFskWidths[] = {250, 500, 1000, 1500};
    const auto use_notches = [&](FilterReadings r) {
        use(r);
        r.notch = 2;
        for (r.notch_position = 0; r.notch_position < 128; r.notch_position++) use(r);
    };
    for (int i = 0; i < 14; i++) {
        for (int j = 0; j < 15; j++) {
            FilterReadings r = with(kCw, &FilterReadings::shift_hz, 300 + 50 * j);
            r.fw_hz = kWidths[i];
            use_notches(r);
            r = with(with(kSsb, &FilterReadings::sl, i), &FilterReadings::sh, j);
            if (j == 14) continue;
            r.width_shift = true;
            use_notches(r);
            r.width_shift = false;
            if (i < 12 && filter_view(r).width_hz >= 200) use_notches(r);
            r.cat_mode = 5;
            if (i < 4 && j < 4) use(r);
        }
    }
    for (const int width : kFskWidths) {
        FilterReadings r = with(kCw, &FilterReadings::fw_hz, width);
        r.cat_mode = 6;
        use_notches(r);
    }
}

std::string name_of(Form form, const FilterReadings &r) {
    const radio::FilterView view = filter_view(r);
    return "form " + std::to_string(static_cast<int>(form)) + " mode " + std::to_string(r.cat_mode) + (r.width_shift ? " width/shift " : " ") +
           std::to_string(view.low_hz) + "-" + std::to_string(view.high_hz) + " notch " +
           (r.notch >= 2 ? std::to_string(radio::notch_hz(r.notch_position)) : "off");
}

// Many cases with the same fault are one line
struct Faults {
    const char *what;
    int count = 0;
    std::string first;
    void add(const std::string &where) {
        if (count++ == 0) first = where;
    }
    ~Faults() { check(count == 0, std::string(what) + ": " + std::to_string(count) + " times, first: " + first); }
};

// What the connection to the radio does with the large filter
struct Bench {
    MainScreen main;
    const LargeFilter &filter = main.large_filter();
    radio::FilterEditor editor;
    std::optional<FilterControl> active;
    Form form = Form::Closed;
    bool solid = true;
    lv_obj_t *screen = nullptr;
    lv_timer_t *timer = nullptr;

    Bench() {
        MainScreen::Actions actions = kActions;
        actions.large_filter = {
            .hold = {[](void *b, FilterHandle handle) { self(b).hold(handle); }, this},
            .pull = {[](void *b, float distance, float per_hz) { self(b).pull(distance, per_hz); }, this},
            .release = {[](void *b) { self(b).release(); }, this},
            .choose_filter = {[](void *, int key) { s_pressed += key == 0 ? "A " : "B "; }, nullptr},
            .choose_notch = {[](void *, int key) { s_pressed += std::array{"OFF ", "AUTO ", "MAN ", "WIDE "}[key]; }, nullptr},
            .step_notch = {[](void *b, int steps) { self(b).step(steps); }, this},
        };
        screen = main.create(actions);
        lv_screen_load(screen);
        timer = lv_timer_create([](lv_timer_t *t) { self(lv_timer_get_user_data(t)).tick(); }, 20, this);
    }
    ~Bench() {
        lv_timer_delete(timer);
        lv_screen_load(create_screen());
    }

    static Bench &self(void *bench) { return *static_cast<Bench *>(bench); }
    void show() { main.show_large_filter(large_filter_data(editor, form, active, solid)); }
    void hold(FilterHandle handle) {
        s_pressed += "hold ";
        active = control_of(handle);
        editor.hold(*active);
        show();
    }
    void pull(float distance, float per_hz) {
        editor.pull(distance, per_hz);
        show();
    }
    void release() {
        s_pressed += "release ";
        editor.release();
        show();
    }
    void step(int steps) {
        s_pressed += steps < 0 ? "- " : "+ ";
        editor.step_notch(steps);
        show();
    }
    void tick() {
        if (editor.idle()) return;
        editor.tick(lv_tick_get(), [](const char *message) {
            s_sent += message;
            return true;
        });
        show();
    }

    void tell(const FilterReadings &readings) {
        editor.set_radio(readings);
        show();
    }
    void open(Form next, const FilterReadings &readings, std::optional<FilterControl> turned = {}) {
        editor = {};
        active = turned;
        form = Form::Closed;
        show();
        form = next;
        main.show_strip(next == Form::Filter ? StripData{.name = "FILTER"} : next == Form::Notch ? StripData{.name = "NOTCH"} : StripData{});
        tell(readings);
        sim_run(500);
        s_pressed.clear();
        s_sent.clear();
    }
    Data data() const { return large_filter_data(editor, form, active, solid); }
    std::string commands() { return std::exchange(s_sent, {}); }
};

float handle_x(const Bench &bench, FilterHandle handle, bool last = true) {
    float x = -1;
    for (const auto &zone : bench.filter.touch()) {
        if (zone.handle != handle) continue;
        x = (zone.left + zone.right) / 2;
        if (!last) break;
    }
    return x;
}

float units_per_hz(const Bench &bench) {
    const auto at = LargeFilterLayout::of(bench.data());
    return (at.right - at.left) / static_cast<float>(at.ruler.to_hz - at.ruler.from_hz);
}

// The finger moves in steps, as the touch panel reports it
void slide(Point from, float to_x, int steps = 10) {
    for (int i = 1; i <= steps; i++) finger(true, {from.x + (to_x - from.x) * i / steps, from.y}, 20);
}

void pull(Bench &bench, FilterHandle handle, float hz, bool last = true) {
    const Point at = {handle_x(bench, handle, last), kRulerY};
    const float to = at.x + hz * units_per_hz(bench);
    finger(true, at);
    slide(at, to);
    finger(true, {to, at.y}, 40);
    finger(false, {to, at.y}, 40);
}

}  // namespace
