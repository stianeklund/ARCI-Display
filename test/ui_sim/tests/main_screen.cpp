// The whole main screen: changing from any state to any other, equal data, short messages, and which action answers
// at points all over the screen, compared with the touch areas of the design.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "main_screen/layout.h"
#include "main_screen/top_layout.h"
#include "screen.h"
#include "states.h"

namespace {

using namespace ui;

constexpr float kHigher = main_layout::kTopPanelHeight - 140;  // Than the panel of the design

int failures = 0;
std::vector<lv_area_t> invalidated;
std::string pressed;

void check(bool good, const std::string &step, const std::string &what) {
    if (good) return;
    failures++;
    std::printf("FAILED  %s: %s\n", step.c_str(), what.c_str());
}

const MainScreen::Actions kActions = {
    .function_key = {[](void *, FunctionKey key) { pressed += "word " + std::to_string(int(key)); }, nullptr},
    .bottom_key = {[](void *, BottomKey key) { pressed += "field " + std::to_string(int(key)); }, nullptr},
    .open_filter = {[](void *) { pressed += "filter"; }, nullptr},
    .open_settings = {[](void *) { pressed += "settings"; }, nullptr},
    .open_bands = {[](void *) { pressed += "bands"; }, nullptr},
    .choose = {[](void *, int option) { pressed += "option " + std::to_string(option); }, nullptr},
    .close_strip = {[](void *) { pressed += "CLOSE"; }, nullptr},
    .large_filter = {},
};

// The picture of a state on a screen that never showed anything else
std::vector<uint16_t> fresh_picture(lv_obj_t *next, const char *state) {
    MainScreen fresh;
    lv_screen_load(fresh.create({}));
    show_main_screen(fresh, state);
    sim_refresh_us();
    const auto result = picture();
    lv_screen_load(next);
    return result;
}

void check_changes(MainScreen &shown, lv_obj_t *screen) {
    std::vector<std::vector<uint16_t>> expected;
    for (const char *state : kMainScreenStates) expected.push_back(fresh_picture(screen, state));

    for (size_t from = 0; from < kMainScreenStates.size(); from++) {
        for (size_t to = 0; to < kMainScreenStates.size(); to++) {
            const std::string step = std::string(kMainScreenStates[from]) + " to " + kMainScreenStates[to];
            show_main_screen(shown, kMainScreenStates[from]);
            sim_refresh_us();
            show_main_screen(shown, kMainScreenStates[to]);
            sim_refresh_us();
            check(picture() == expected[to], step, "the picture differs from a new screen");
            if (from != to) continue;
            invalidated.clear();
            show_main_screen(shown, kMainScreenStates[to]);
            check(invalidated.empty(), step, "equal data is drawn again");
        }
    }
}

void check_message(MainScreen &shown) {
    show_main_screen(shown, "Locked");
    sim_refresh_us();
    const auto before = picture();
    sim_reset_stats();
    shown.show_message("ON AIR");
    sim_run(1000);
    std::printf("A message draws %u pixels\n", static_cast<unsigned>(sim_stats.pixels));
    const auto with_message = picture();
    check(before != with_message, "Message", "is not shown");
    shown.show_field(field_state("Locked"));
    shown.show_message("ON AIR");  // Stays for the full time after the last one
    sim_run(1300);
    check(picture() == with_message, "Message", "goes too early");
    sim_run(200);
    check(picture() == before, "Message", "is still there, or left something");
}

// The number of an option by its name in the design
std::string option_named(const char *state, const char *name) {
    const StripData strip = strip_state(without_large_meter(state));
    for (int i = 0; i < StripData::kMaxOptions; i++) {
        const char *label = strip.options[i].label;
        if (label != nullptr && std::strcmp(label, name) == 0) return "option " + std::to_string(i);
    }
    const bool extra = strip.extra.label != nullptr && std::strcmp(strip.extra.label, name) == 0;
    return extra ? "option " + std::to_string(StripData::kExtra) : "unknown option";
}

struct Hit {
    std::string action;
    float x, y, w, h;
    bool contains(float at_x, float at_y, float more) const {
        return at_x > x - more && at_x < x + w + more && at_y > y - more && at_y < y + h + more;
    }
};

std::vector<Hit> hits_of_design(const char *state) {
    const auto file = std::filesystem::path(__FILE__).parent_path().parent_path() / "reference" / (kWide ? "1280x720" : "800x480") /
                      (std::string(state) + ".json");
    std::ifstream in(file);
    std::vector<Hit> hits;
    bool started = false;
    for (std::string line; std::getline(in, line);) {
        started |= line.find("\"hits\"") != std::string::npos;
        char name[40];
        Hit hit;
        if (!started || std::sscanf(line.c_str(), "{\"name\": \"%39[^\"]\", \"x\": %f, \"y\": %f, \"w\": %f, \"h\": %f", name, &hit.x,
                                    &hit.y, &hit.w, &hit.h) != 5) {
            continue;
        }
        int column = 0;
        while (column < main_layout::kColumns - 1 && hit.x + hit.w / 2 > main_layout::column_x(column + 1)) column++;
        hit.action = name;
        if (hit.y > 60 && hit.y < 300) hit.y += kHigher;  // Function words and frequency move with the panel
        if (hit.y == main_layout::kWordsTouchY) hit.action = "word " + std::to_string(column);
        if (hit.y == main_layout::kBottomTouchY) hit.action = "field " + std::to_string(column < 5 ? column : column - 2);
        if (hit.y > main_layout::kBottomRowY) hit.action = option_named(state, name);
        if (hit.action == "frequency: bands") hit.action = "bands";
        // The filter and the gear have other places than in the design. They must not become smaller
        namespace half = top_layout::half;
        const bool large = with_large_meter(state);
        if (hit.action == "filter") {
            const float width = (large ? half::kFilterWidth : top_layout::kFilterWidth) + 16;
            check(width >= hit.w, state, "the filter has less room for the finger");
            hit.x = (large ? half::kRightX : top_layout::kFilterX) - 8;
            hit.w = width;
            hit.h += kHigher;
        }
        if (hit.action == "settings" && hit.x < kWidth / 2) hit.x = half::kGearX - 11;
        hits.push_back(hit);
    }
    // Not in the design: until the antenna strip exists, a touch on ANT changes ANT 1 and 2
    if (std::any_of(hits.begin(), hits.end(), [](const Hit &hit) { return hit.action == "field 0"; })) {
        using namespace main_layout;
        hits.push_back({"field " + std::to_string(int(BottomKey::Antenna)), column_x(4), kBottomTouchY, 2 * kColumnPitch,
                        kKeyNamesY - kBottomTouchY});
    }
    // Nor the notch in FM, which says why not
    constexpr int kNotch = static_cast<int>(FunctionKey::Notch);
    if (function_row_state(state)[FunctionKey::Notch].state == LampState::Blocked) {
        using namespace main_layout;
        hits.push_back({"word " + std::to_string(kNotch), column_x(kNotch) - 1, kWordsTouchY, kColumnPitch + 2, kWordsTouchHeight});
    }
    return hits;
}

void check_touch(MainScreen &shown, const char *state) {
    constexpr float kEdge = 1;  // An edge may be this far away from the design
    show_main_screen(shown, state);
    const std::vector<Hit> hits = hits_of_design(state);
    size_t answered = 0, points = 0;
    for (const float y : {1, 30, 52, 57, 94, 99, 120, 138, 143, 149, 154, 200, 270, 275, 300, 340, 363, 369, 400, 440, 445, 470}) {
        for (float x = 1; x < kWidth; x += 3) {
            pressed.clear();
            sim_touch(true, px(x), px(y));
            sim_run(35);
            sim_touch(false, px(x), px(y));
            sim_run(35);
            points++;
            answered += !pressed.empty();
            bool good = pressed.empty() && std::none_of(hits.begin(), hits.end(), [&](const Hit &h) { return h.contains(x, y, -kEdge); });
            for (const Hit &hit : hits) good |= hit.contains(x, y, kEdge) && pressed == hit.action;
            check(good, state, "wrong action \"" + pressed + "\" at " + std::to_string(int(x)) + "," + std::to_string(int(y)));
        }
    }
    std::printf("%-14s %zu touch areas, %zu of %zu points answer\n", state, hits.size(), answered, points);
    check(!hits.empty() && answered > 0, state, "nothing answers");
}

}  // namespace

int main() {
    lv_display_t *display = start_display();
    lv_display_add_event_cb(
        display, [](lv_event_t *event) { invalidated.push_back(*static_cast<lv_area_t *>(lv_event_get_param(event))); },
        LV_EVENT_INVALIDATE_AREA, nullptr);
    {
        MainScreen shown;
        lv_obj_t *screen = shown.create(kActions);
        lv_screen_load(screen);
        check_changes(shown, screen);
        check_message(shown);
        for (const char *state : {"SSB_receive", "SSB_transmit", "CW_with_RIT", "FT8_receive", "Everything_on", "Memory_channel",
                                  "Refused_on_air", "Choose_tuner", "Choose_tuner_refused_when_locked", "Choose_mode", "Choose_mode_in_CW",
                                  "Choose_mode_with_some_not_available", "Choose_AGC", "Choose_NR", "Choose_NB", "Choose_band",
                                  "Choose_filter", "Type_a_frequency", "Link_lost", "Radio_off",
                                  "Large_SSB_receive", "Large_Turn_AF_gain", "Large_SSB_transmit", "Large_Choose_tuner",
                                  "Large_Link_lost", "Large_Radio_off"}) {
            check_touch(shown, state);
        }
        lv_screen_load(create_screen());
    }
    std::printf(failures == 0 ? "all good\n" : "%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
