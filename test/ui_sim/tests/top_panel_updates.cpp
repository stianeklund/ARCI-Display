// What the top panel redraws after small changes, that nothing old stays on the screen, and its touch areas.
#include <cstdio>

#include "main_screen/top_layout.h"
#include "main_screen/top_panel.h"
#include "screen.h"

namespace {
using ui::TopPanelData;
using Radio = ui::RadioState;
using Track = ui::TurnedValue::Track;

// Three full rows of the 800 wide screen. The bars of the design are 26 longer on the wide screen
constexpr double kFullSwingLimit = 12500.0 * (ui::top_layout::kMetersWidth - 42) / 298;
constexpr uint32_t kMostAreas = 9;

ui::TopPanel s_panel;
int s_failures = 0;

void check(bool good, const char *what) {
    if (good) return;
    std::printf("FAILED: %s\n", what);
    s_failures++;
}

double logical_pixels() { return static_cast<double>(sim_stats.pixels) / (ui::kScale * ui::kScale); }

// Shows data, prints what it costs, and checks it against a limit in logical pixels
void measure(const char *name, const TopPanelData &data, double limit) {
    sim_reset_stats();
    s_panel.set(data);
    sim_refresh_us();
    std::printf("%-34s %6.0f logical px %6llu px %2u areas %3u draw tasks\n", name, logical_pixels(),
                static_cast<unsigned long long>(sim_stats.pixels), sim_stats.areas, sim_stats.tasks);
    if (logical_pixels() > limit) {
        std::printf("  limit %.0f\n", limit);
        check(false, name);
    }
    check(sim_stats.areas <= kMostAreas, "too many areas");
    sim_reset_stats();
    s_panel.set(data);
    sim_refresh_us();
    check(sim_stats.pixels == 0, "equal data redraws something");
}

TopPanelData receive() {
    return {.radio = Radio::Receive,
            .meters = {.signal = 0.7f, .signal_peak = 0.75f},
            .clock = "11:26:34",
            .filter = {'A', "2.6k", {.low_hz = 200, .high_hz = 2800}},
            .gains = {0.45f, 1, false}};
}

TopPanelData transmit() {
    TopPanelData data = receive();
    data.radio = Radio::Transmit;
    return data;
}

void measure_updates() {
    measure("whole panel", receive(), 1e9);

    TopPanelData data = receive();
    data.meters.signal = 0;
    data.meters.signal_peak = 0;
    s_panel.set(data);
    data.meters.signal = 1;
    sim_refresh_us();
    measure("S meter, full swing", data, kFullSwingLimit / 3);
    data = receive();
    s_panel.set(data);
    sim_refresh_us();
    data.meters.signal += 1.0f / 43;
    measure("S meter, one segment", data, 10 * 14);

    data = receive();
    s_panel.set(data);
    sim_refresh_us();
    data.clock = "11:26:35";
    measure("clock, next second", data, 600);
    data.clock = "11:26:40";
    measure("clock, next ten seconds", data, 1000);
    data.clock = "12:00:00";
    measure("clock, next hour", data, 2600);

    data.filter.graph.low_hz = 300;
    data.filter.width_text = "2.5k";
    measure("low cut, one step", data, 3000);
    data.filter.graph.high_hz = 2600;
    data.filter.width_text = "2.3k";
    measure("high cut, one step", data, 3500);
    data.filter.graph.notch_hz = 1150;
    data.filter.graph.notch_marked = true;
    measure("notch appears", data, 1500);
    data.filter.graph.notch_hz = 1170;
    measure("notch, one step", data, 1500);
    data.gains.af = 0.47f;
    measure("AF gain, one step", data, 300);

    ui::TurnedValue value = {"RF POWER", "PWR", "95 W", Track::Level, 90 / 95.0f};
    data.turned = &value;
    measure("a value opens", data, 13500);
    value.text = "90 W";
    value.fraction = 85 / 95.0f;
    measure("value, one step", data, 2200);
    data.turned = nullptr;
    measure("a value closes", data, 13500);

    s_panel.set(receive());
    sim_refresh_us();
    data = transmit();
    measure("receive to transmit", data, 30000);
    data.meters.power = data.meters.alc = data.meters.swr = 1;
    measure("three meters, full swing", data, kFullSwingLimit);
    data.meters.power = data.meters.alc = data.meters.swr = 0;
    measure("three meters, back to zero", data, kFullSwingLimit);
    data.meters.high_swr = true;
    measure("high SWR", data, 42 * 14 + 50);
    data.processor = true;
    measure("PROC on", data, 7000);
}

// Goes through many states, some of them small steps, and compares each with the same state drawn from nothing
void check_nothing_old_stays() {
    static constexpr const char *kClocks[] = {"11:26:34", "11:26:35", "12:00:00", "07:41:11"};
    static constexpr const char *kWidths[] = {"2.6k", "500", "50", "1.1k"};
    static constexpr ui::TurnedValue kTurned[] = {
        {"RF POWER", "PWR", "100 W", Track::Level, 1},
        {"RF POWER", "PWR", "5 W", Track::Level, 0},
        {"RIT/XIT OFFSET", "OFFSET", "\xE2\x88\x92" "9990 Hz", Track::Offset, 0.0005f},
        {"RIT/XIT OFFSET", "OFFSET", "+120 Hz", Track::Offset, 0.506f},
        {"FILTER WIDTH", "WIDTH", "500 Hz", Track::None, 0},
    };
    uint32_t seed = 1;
    const auto random = [&](int count) {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<int>((seed >> 16) % static_cast<uint32_t>(count));
    };
    TopPanelData data = receive();
    for (int step = 0; step < 150; step++) {
        for (int changes = 1 + random(3); changes > 0; changes--) {
            switch (random(12)) {
                case 0: data.radio = static_cast<Radio>(random(4)); break;
                case 1: data.radio = random(2) != 0 ? Radio::Transmit : Radio::Receive; break;
                case 2: data.processor = random(2) != 0; break;
                case 3: data.meters = {random(101) / 100.0f, random(101) / 100.0f, random(101) / 100.0f, random(101) / 100.0f,
                                       random(101) / 100.0f, random(101) / 100.0f, random(101) / 100.0f, random(2) != 0}; break;
                case 4: data.clock = kClocks[random(4)]; break;
                case 5: data.filter.width_text = kWidths[random(4)]; data.filter.name = random(2) != 0 ? 'A' : 'B'; break;
                case 6: data.filter.graph.low_hz = random(20) * 50 - 200; break;
                case 7: data.filter.graph.high_hz = data.filter.graph.low_hz + 50 + random(50) * 50; break;
                case 8: data.filter.graph.notch_hz = random(3) * random(1500); data.filter.graph.notch_wide = random(2) != 0;
                        data.filter.graph.notch_marked = random(2) != 0; break;
                case 9: data.filter.graph.solid = random(3) != 0; data.filter.graph.full_scale_hz = random(2) != 0 ? 3600 : 1800; break;
                case 10: data.gains = {random(256) / 255.0f, random(256) / 255.0f, random(4) == 0}; break;
                case 11: data.turned = random(2) != 0 ? &kTurned[random(5)] : nullptr; data.large_filter_open = random(2) != 0; break;
            }
        }
        s_panel.set(data);
        sim_refresh_us();
        const auto changed = picture();
        lv_obj_invalidate(lv_screen_active());
        sim_refresh_us();
        if (changed != picture()) {
            std::printf("  step %d\n", step);
            check(false, "something old stays on the screen");
        }
    }
}

int s_filter_opened = 0, s_settings_opened = 0;

// The finger goes down in logical units. Returns after the press only, or after the release too
void press(float x, float y, bool release) {
    sim_touch(true, ui::px(x), ui::px(y));
    sim_run(60);
    if (!release) return;
    sim_touch(false, ui::px(x), ui::px(y));
    sim_run(60);
}

void check_touch() {
    constexpr float kFilterLeft = ui::top_layout::kFilterX - 8, kFilterRight = kFilterLeft + ui::top_layout::kFilterWidth + 16;
    s_panel.set(receive());
    press(kFilterLeft + 1, 94, false);
    check(s_filter_opened == 1, "the filter must answer on press, in its lower left corner");
    press(kFilterRight - 2, 2, true);
    check(s_filter_opened == 1, "a finger that slides must not press again");
    press(kFilterRight - 2, 2, true);
    check(s_filter_opened == 2, "upper right corner of the filter");
    press(kFilterLeft - 2, 50, true);
    press(kFilterRight + 2, 50, true);
    press(kFilterLeft + 50, 98, true);
    check(s_filter_opened == 2, "touch beside the filter");
    press(ui::kWidth - 2, 2, true);
    press(ui::kWidth - 53, 52, true);
    check(s_settings_opened == 2, "corners of the gear");
    press(ui::kWidth - 57, 30, true);
    press(ui::kWidth - 20, 56, true);
    check(s_settings_opened == 2, "touch beside the gear");

    TopPanelData data = receive();
    data.strip_open = true;
    s_panel.set(data);
    press(kFilterLeft + 50, 50, true);
    press(ui::kWidth - 20, 20, true);
    check(s_filter_opened == 2 && s_settings_opened == 2, "no touch while a strip is open");
    data.strip_open = false;
    for (const Radio radio : {Radio::NoLink, Radio::Off}) {
        data.radio = radio;
        s_panel.set(data);
        press(kFilterLeft + 50, 50, true);
        press(ui::kWidth - 20, 20, true);
    }
    check(s_filter_opened == 2, "no filter without the radio");
    check(s_settings_opened == 4, "the gear works without the radio");
}
}  // namespace

int main() {
    start_display();
    lv_obj_t *screen = ui::create_screen();
    lv_screen_load(screen);
    s_panel.create(screen, {.open_filter = {[](void *) { s_filter_opened++; }, nullptr},
                            .open_settings = {[](void *) { s_settings_opened++; }, nullptr}});
    sim_refresh_us();
    measure_updates();
    check_nothing_old_stays();
    check_touch();
    std::printf("%zu bytes for the panel, %d failures\n", sizeof s_panel, s_failures);
    return s_failures == 0 ? 0 : 1;
}
