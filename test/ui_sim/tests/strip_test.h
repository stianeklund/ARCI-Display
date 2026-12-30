// A main screen that tells what was touched and what is drawn again, for the tests of the strips.
#pragma once

#include <cstdio>
#include <string>
#include <vector>

#include "main_screen/main_screen.h"
#include "screen.h"
#include "states.h"

inline int s_failures = 0;
inline std::vector<lv_area_t> s_invalidated;
inline std::string s_pressed;
inline ui::MetersAtTop s_meters = ui::MetersAtTop::Three;  // At the top of every state that is shown

inline void check(bool good, const std::string &what) {
    if (good) return;
    std::printf("FAILED: %s\n", what.c_str());
    s_failures++;
}

inline const ui::MainScreen::Actions kActions = {
    .function_key = {[](void *, ui::FunctionKey) { s_pressed += "word "; }, nullptr},
    .bottom_key = {[](void *, ui::BottomKey) { s_pressed += "field "; }, nullptr},
    .open_filter = {[](void *) { s_pressed += "filter "; }, nullptr},
    .open_settings = {[](void *) { s_pressed += "settings "; }, nullptr},
    .open_bands = {[](void *) { s_pressed += "bands "; }, nullptr},
    .open_macros = {[](void *) { s_pressed += "macros "; }, nullptr},
    .open_waterfall = {[](void *) { s_pressed += "waterfall "; }, nullptr},
    .choose = {[](void *, int option) { s_pressed += std::to_string(option) + " "; }, nullptr},
    .close_strip = {[](void *) { s_pressed += "CLOSE "; }, nullptr},
    .large_filter = {},
};

inline void start_counted_display() {
    lv_display_add_event_cb(
        start_display(), [](lv_event_t *event) { s_invalidated.push_back(*static_cast<lv_area_t *>(lv_event_get_param(event))); },
        LV_EVENT_INVALIDATE_AREA, nullptr);
}

inline void finger(bool down, ui::Point at, uint32_t ms = 70) {
    sim_touch(down, ui::px(at.x), ui::px(at.y));
    sim_run(ms);
}

inline std::string tap(ui::Point at) {
    s_pressed.clear();
    finger(true, at);
    finger(false, at);
    return s_pressed;
}

inline void show_values(ui::MainScreen &screen, const char *state) {
    show_main_screen(screen, (s_meters == ui::MetersAtTop::OneLarge ? std::string("Large_") + state : state).c_str());
}

inline void show(ui::MainScreen &screen, const char *state) {
    show_values(screen, state);
    sim_refresh_us();
}

inline bool inside(const lv_area_t &area, const ui::Rect &limit) {
    const lv_area_t all = ui::to_px(limit);
    return area.x1 >= all.x1 && area.y1 >= all.y1 && area.x2 <= all.x2 && area.y2 <= all.y2;
}
