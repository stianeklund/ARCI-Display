// All parts of the main screen change at once. LVGL draws the whole screen when it runs out of places for changed areas,
// so this checks that there are enough (LV_INV_BUF_SIZE).
#include <cstdio>

#include "main_screen/bottom_row.h"
#include "main_screen/field.h"
#include "main_screen/function_row.h"
#include "main_screen/key_names.h"
#include "main_screen/top_panel.h"
#include "screen.h"

namespace {
using namespace ui;

int s_failures = 0;

struct Data {
    TopPanelData top;
    FieldData field;
    FunctionRowValues functions;
    BottomRowValues bottom;
    KeyNamesValues names;

    void radio(RadioState state) { top.radio = field.radio = functions.radio = bottom.radio = names.radio = state; }
};

struct MainScreen {
    lv_obj_t *screen = create_screen();
    TopPanel top;
    Field field;
    FunctionRow functions;
    BottomRow bottom;
    KeyNames names;

    MainScreen() {
        top.create(screen, {});
        field.create(screen, {});
        functions.create(screen, {});
        bottom.create(screen, {});
        names.create(screen);
    }
    void show(const Data &data) {
        top.set(data.top);
        field.show(data.field);
        functions.show(data.functions);
        bottom.show(data.bottom);
        names.show(data.names);
    }
};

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
    data.bottom = {.mode = "USB", .band = "20 m", .agc = "SLOW", .antenna = "Triband", .data_available = true};
    data.names.names = {"20M FT8", "10M FT8", "30M CW", "CQ CALL", "TNX 73", nullptr};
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
    data.field.split = data.field.locked = true;
    data.functions.words = {{{LampState::On, "BK-IN"}, {LampState::On}, {}, {LampState::Off, "CARR"}, {}, {LampState::On},
                             {LampState::On}, {}, {}}};
    data.bottom = {.mode = "CW", .band = "40 m", .agc = "FAST", .antenna = "Inverted V", .split = true, .rit = true, .xit = true,
                   .split_offset = "+4.6", .offset = "+0.12"};
    data.names.names = {"CQ", "TEST", "599", "AGN", "QRZ", "TU"};
    data.radio(RadioState::Receive);
    return data;
}

void step(MainScreen &shown, const char *name, const Data &data) {
    sim_reset_stats();
    shown.show(data);
    sim_refresh_us();
    const double share = 100.0 * static_cast<double>(sim_stats.pixels) / (kScreenWidthPx * kScreenHeightPx);
    std::printf("%-24s %2u areas %3.0f %% of the screen\n", name, static_cast<unsigned>(sim_stats.areas), share);
    const auto updated = picture();
    lv_obj_invalidate(shown.screen);
    sim_refresh_us();
    if (share > 65 || updated != picture()) {
        s_failures++;
        std::printf("FAILED  %s: %s\n", name, share > 65 ? "too much is drawn again" : "something old is left");
    }
}
}  // namespace

int main() {
    start_display();
    MainScreen shown;
    lv_screen_load(shown.screen);
    shown.show(ssb());
    sim_refresh_us();
    step(shown, "Another band and mode", cw());
    Data data = cw();
    data.radio(RadioState::Transmit);
    data.top.meters = {.power = 1, .power_peak = 1, .alc = 0.5f, .swr = 0.132f};
    step(shown, "Transmit", data);
    step(shown, "Back", ssb());
    return s_failures == 0 ? 0 : 1;
}
