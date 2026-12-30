// All parts of the main screen change at once. LVGL draws the whole screen when it runs out of places for changed areas,
// so this checks that there are enough (LV_INV_BUF_SIZE).
#include <cstdio>
#include <vector>

#include "main_screen/main_screen.h"
#include "main_screen/top_layout.h"
#include "screen.h"

namespace {
using namespace ui;

int s_failures = 0;
std::vector<lv_area_t> s_changed;

struct Data {
    TopPanelData top;
    FieldData field;
    FunctionRowValues functions;
    BottomValues bottom;
    KeyNamesValues names;

    void radio(RadioState state) { top.radio = field.radio = functions.radio = bottom.radio = names.radio = state; }
};

void show(MainScreen &screen, const Data &data) {
    screen.show_top(data.top);
    screen.show_field(data.field);
    screen.show_functions(data.functions);
    screen.show_bottom(data.bottom);
    screen.show_key_names(data.names);
}

Data ssb() {
    Data data;
    data.top.meters = {.signal = 0.7f, .signal_peak = 0.75f};
    data.top.clock = "11:26:34";
    data.top.filter = {'A', "2.6k", {.low_hz = 200, .high_hz = 2800}};
    data.top.gains = {0.45f, 1, false};
    data.field.main_hz = 14195000;
    data.field.second_hz = 14200000;
    data.functions[FunctionKey::Tuner].state = data.functions[FunctionKey::Preamp].state = LampState::On;
    data.functions[FunctionKey::NoiseReduction] = {LampState::On, "NR1"};
    data.functions[FunctionKey::NoiseBlanker] = {LampState::On, "NB1"};
    data.bottom = {.mode = "USB", .band = "20 m", .agc = "SLOW", .antenna = "Triband", .data_available = true,
                   .data = false, .shifts = {.split = false, .rit = false, .xit = false}};
    data.names.pressed = {"20M FT8", "10M FT8", "30M CW", "CQ CALL", "TNX 73", nullptr};
    data.radio(RadioState::Receive);
    return data;
}

// The band key can change nearly everything
Data cw() {
    Data data = ssb();
    data.top.meters = {.signal = 0.5f, .signal_peak = 0.55f};
    data.top.clock = "12:00:00";
    data.top.filter = {'B', "500", {.low_hz = 450, .high_hz = 950, .full_scale_hz = 1800}};
    data.top.gains = {0.8f, 0.5f, true};
    data.field.main_hz = 7025420;
    data.field.second_hz = 7030000;
    data.field.locked = true;
    data.functions.words = {{{LampState::On, "BK-IN"}, {LampState::On}, {}, {LampState::Off, "CARR"}, {}, {LampState::On},
                             {LampState::On}, {}, {}}};
    data.bottom = {.mode = "CW", .band = "40 m", .agc = "FAST", .antenna = "Inverted V", .data = false,
                   .shifts = {.split = true, .rit = true, .xit = true, .split_offset = "+4.6", .offset = "+0.12"}};
    data.field.shifts = data.bottom.shifts;
    data.names.held = {"TEST", "599", "AGN", "QRZ", "TU", "CQ"};
    data.names.pressed = {"CQ", "TEST", "599", "AGN", "QRZ", "TU"};
    data.radio(RadioState::Receive);
    return data;
}

void step(MainScreen &shown, const char *name, const Data &data) {
    sim_reset_stats();
    show(shown, data);
    sim_refresh_us();
    const double share = 100.0 * static_cast<double>(sim_stats.pixels) / (kScreenWidthPx * kScreenHeightPx);
    std::printf("%-24s %2u areas %3.0f %% of the screen\n", name, static_cast<unsigned>(sim_stats.areas), share);
    const auto updated = picture();
    lv_obj_invalidate(lv_screen_active());
    sim_refresh_us();
    if (share > 65 || updated != picture()) {
        s_failures++;
        std::printf("FAILED  %s: %s\n", name, share > 65 ? "too much is drawn again" : "something old is left");
    }
}
// Whether anything left or right of x was drawn again since the last call, in real pixels
bool drawn_beside(float x, bool left) {
    bool found = false;
    for (const lv_area_t &area : s_changed) found |= area.x2 > 0 && (left ? area.x1 < px(x) : area.x2 >= px(x));  // LVGL asks for rounding with x2 = 0
    s_changed.clear();
    return found;
}

// With the frequency at the top it stands beside the meters, which move all the time: neither draws the other again
void check_beside_the_meters(MainScreen &shown) {
    for (const MetersAtTop meters : {MetersAtTop::Three, MetersAtTop::OneLarge}) {
        const bool large = meters == MetersAtTop::OneLarge;
        const float between = large ? top_layout::half::kMiddleX : top_layout::kFilterX - 16;
        shown.arrange(KeyNamesShown::Press, Waterfall::Large, meters);
        Data data = ssb();
        data.top.meters_at_top = meters;
        show(shown, data);
        sim_refresh_us();
        s_changed.clear();

        data.top.meters = {.signal = 0.1f, .signal_peak = 0.9f};
        show(shown, data);
        sim_refresh_us();
        const bool meters_alone = !s_changed.empty() && !drawn_beside(between, false);
        data.field.main_hz = 14195001;
        show(shown, data);
        sim_refresh_us();
        const bool digit_alone = !s_changed.empty() && !drawn_beside(between, true);
        if (!meters_alone || !digit_alone) {
            s_failures++;
            std::printf("FAILED  %s: %s\n", large ? "One large meter" : "Three meters",
                        meters_alone ? "a digit draws the meters" : "the meters draw the frequency");
        }
    }
}
}  // namespace

int main() {
    lv_display_t *display = start_display();
    lv_display_add_event_cb(
        display, [](lv_event_t *event) { s_changed.push_back(*static_cast<lv_area_t *>(lv_event_get_param(event))); },
        LV_EVENT_INVALIDATE_AREA, nullptr);
    MainScreen shown;
    lv_screen_load(shown.create({}));
    for (const KeyNamesShown names : {KeyNamesShown::Press, KeyNamesShown::PressAndHold, KeyNamesShown::Off, KeyNamesShown::TouchKey}) {
        shown.arrange(names);
        show(shown, ssb());
        sim_refresh_us();
        step(shown, "Another band and mode", cw());
        Data data = cw();
        data.radio(RadioState::Transmit);
        data.top.meters = {.power = 1, .power_peak = 1, .alc = 0.5f, .swr = 0.132f};
        step(shown, "Transmit", data);
        step(shown, "Back", ssb());
    }
    check_beside_the_meters(shown);
    lv_screen_load(create_screen());
    return s_failures == 0 ? 0 : 1;
}
