// What the tests of the receive filter on the main screen share: open it, pull a handle, turn a knob of the console.
#pragma once

#include "model/main_view_bench.h"

#include <string>
#include <vector>

#include "main_screen/large_filter_layout.h"

namespace {

using ui::FilterHandle;
using ui::LargeFilterData;
using ui::LargeFilterLayout;
using ui::TopPanelData;

constexpr float kRulerY = ui::main_layout::kBottomRowY + 60;
constexpr ui::Point kManual = {50, ui::main_layout::kBottomRowY + 85}, kOff = {50, ui::main_layout::kBottomRowY + 30};
constexpr ui::Point kAuto = {125, ui::main_layout::kBottomRowY + 30};
constexpr ui::Point kPlus = {ui::kWidth - 160, kRulerY};

inline void touch(ui::Point at) { tap(at.x, at.y); }

inline void console(const char *message) {
    s_console = radio::parse_console_message(message);
    run_with_messages(100);
}

inline bool large_filter_open() { return !lv_obj_is_hidden(lv_obj_get_child(s_screen, -2)); }
inline bool strip_open() { return !lv_obj_is_hidden(lv_obj_get_child(s_screen, -3)); }

inline void open_filter() {
    touch({large_meter() ? ui::top_layout::half::kRightX + 40 : ui::top_layout::kFilterX + 40, 50});
    run_with_messages(500);
    check(large_filter_open() && strip_open(), "the small filter opens the large one");
    take_sent();
}
inline void open_notch() {
    tap(FunctionKey::Notch);
    run_with_messages(500);
    take_sent();
}
inline void radio_off() {
    s_power = CatPowerReport::Off;
    run_with_messages(1200);
}
inline void radio_on() {
    run_with_messages(1000);
    s_power = CatPowerReport::On;
    event(Kind::MainMeter, 21);
    run_with_messages(1200);
    event(Kind::MainMeter, 21);
}
inline void close_strip() {
    run_with_messages(500);
    if (strip_open()) touch(kClose);
    run_with_messages(500);
}

// Where a handle stands, from what states/ shows on the screen now
struct Place {
    float x, per_hz;
    Place(const char *state, FilterHandle handle) {
        const LargeFilterLayout at = LargeFilterLayout::of(large_filter_state(state));
        per_hz = (at.right - at.left) / static_cast<float>(at.ruler.to_hz - at.ruler.from_hz);
        x = -1;
        for (const auto &zone : at.touch()) {
            if (zone.handle == handle) x = (zone.left + zone.right) / 2;
        }
    }
};

inline void slide(float from, float to, uint32_t ms) {
    const int steps = static_cast<int>(ms / 20);
    for (int i = 1; i <= steps; i++) {
        s_message = true;
        finger(true, {from + (to - from) * i / steps, kRulerY}, 20);
    }
}

inline std::vector<std::string> split_up(const std::string &sent) {
    std::vector<std::string> result;
    for (size_t from = 0, to; (to = sent.find(';', from)) != std::string::npos; from = to + 1) result.push_back(sent.substr(from, to - from + 1));
    return result;
}

// The same filter in the top panel and on the ruler
inline Change filter_is(int low_hz, int high_hz, const char *width, FilterHandle active) {
    return [=](MainScreenState &state) {
        ui::FilterGraph::Values &small = state.top.filter.graph;
        LargeFilterData &large = state.large_filter;
        small.low_hz = large.low_hz = low_hz;
        small.high_hz = large.high_hz = high_hz;
        state.top.filter.width_text = width;
        large.width_hz = high_hz - low_hz;
        large.center_hz = (low_hz + high_hz) / 2;
        large.active = active;
    };
}

inline void in_cw() {
    kenwood_if_data_t data = {};
    data.mode = 3;
    data.rit_on = true;
    data.rit_xit_frequency = 120;
    post(radio_if_data_subject, data);
    set(radio_cw_bandwidth_subject, 500);
    set(radio_cw_pitch_hz_subject, 700);
    set(radio_cw_shift_hz_subject, 700);
    set(radio_vox_subject, 1);
    set(radio_nr_subject, 0);
    antenna(2);
    frequencies(7'025'300, 7'030'000);
    event(Kind::MainMeter, 15);
    run_with_messages(2500);
    take_sent();
}
inline void out_of_cw() {
    kenwood_if_data_t data = {};
    data.mode = 2;
    post(radio_if_data_subject, data);
    event(Kind::MainMeter, 21);
    ssb_again();
}

inline int running_timers() {
    int count = 0;
    for (lv_timer_t *timer = lv_timer_get_next(nullptr); timer != nullptr; timer = lv_timer_get_next(timer)) {
        count += !lv_timer_get_paused(timer);
    }
    return count;
}

inline void turn(lv_subject_t &subject, int value) {
    set(subject, value + 1);
    run_with_messages(100);
    set(subject, value);
}

}  // namespace
