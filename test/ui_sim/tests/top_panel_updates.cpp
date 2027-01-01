// What the top panel redraws after small changes, that nothing old stays on the screen, its touch areas, and the block
// beside the filter.
#include <algorithm>
#include <cstdio>

#include "main_screen/top_layout.h"
#include "main_screen/top_panel.h"
#include "screen.h"

namespace {
using ui::TopPanelData;
using Radio = ui::RadioState;
using Track = ui::TurnedValue::Track;
using Judge = ui::TurnedValue::Judge;

using namespace ui::top_layout;
// What the panel may draw in one frame of 33 ms, in real pixels. Only changes that come once may cost more
constexpr double kFrameLimit = (ui::kWide ? 55000 : 20000) / (ui::kScale * ui::kScale);
constexpr double kFullSwingLimit = 3 * kMeterBarHeight * kMeterBarWidth;  // The three bars
constexpr double kColumnLimit = (kRuleY + 8 - kLevelsY) * kRightWidth;    // Gains or a value, and its line
constexpr double kClockLarger = static_cast<double>(kClockSize) / 24;
constexpr double kClockArea = kClockLarger * kClockLarger;  // The limits of the clock are for text of 24
// With one large meter all bars at full swing are more than a frame. main_view.cpp measures how the radio moves them
constexpr double kLargeBar = half::kLeftWidth * kMeterBarHeight, kLongBar = (half::kWidth - kMeterNameWidth) * kMeterBarHeight;
constexpr double kShortBar = half::kShortPitch * kSegments / 2 * kMeterBarHeight;
constexpr double kUpperLine = (ui::kWidth - half::kRightX + 20) * 50, kLowerLine = (half::kWidth + 8) * (kMeterBarHeight + 24);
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
            .filter = {'A', "2.6k", {.low_hz = 200, .high_hz = 2800}}};
}

TopPanelData transmit() {
    TopPanelData data = receive();
    data.radio = Radio::Transmit;
    return data;
}

using History = ui::BesideBlock::History;

History last_minute() {
    History history = {};
    for (size_t i = 0; i < history.size(); i++) history[i] = static_cast<int8_t>(i * 7 % 23);
    return history;
}

History next_second(History history, int dots) {
    std::copy(history.begin() + 1, history.end(), history.begin());
    history.back() = static_cast<int8_t>(dots);
    return history;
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
    data.meters.signal += 1.0f / 30;
    measure("S meter, one dot", data, kMeterBarHeight * kSegmentPitch);

    data = receive();
    s_panel.set(data);
    sim_refresh_us();
    data.clock = "11:26:35";
    measure("clock, next second", data, 600 * kClockArea);
    data.clock = "11:26:40";
    measure("clock, next ten seconds", data, 1000 * kClockArea);
    data.clock = "12:00:00";
    measure("clock, next hour", data, 2600 * kClockArea);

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
    data.muted = true;
    measure("AF gain to 0: MUTE appears", data, 2000);

    ui::TurnedValue value = {"RF POWER", "PWR", "95 W", Track::Level, 90 / 95.0f};
    data.turned = &value;
    measure("a value opens", data, kColumnLimit);
    value.text = "90 W";
    value.fraction = 85 / 95.0f;
    measure("value, one step", data, 3000);
    data.turned = nullptr;
    measure("a value closes", data, kColumnLimit);

    s_panel.set(receive());
    sim_refresh_us();
    data = transmit();
    measure("receive to transmit", data, 30000);
    data.meters.power = data.meters.alc = data.meters.swr = 1;
    measure("three meters, full swing", data, kFullSwingLimit);
    data.meters.power = data.meters.alc = data.meters.swr = 0;
    measure("three meters, back to zero", data, kFullSwingLimit);
    data.meters.high_swr = true;
    measure("high SWR", data, kMeterNameWidth * kMeterBarHeight + 50);
    data.processor = true;
    measure("PROC on", data, 1.2 * kMetersWidth * kMeterBarHeight);
}

void measure_large_meter() {
    TopPanelData data = receive();
    data.meters_at_top = ui::MetersAtTop::OneLarge;
    measure("to one large meter", data, 1e9);
    data.meters.signal = data.meters.signal_peak = 0;
    s_panel.set(data);
    sim_refresh_us();
    data.meters.signal = 1;
    measure("large S meter, full swing", data, kLargeBar);
    data.meters.signal = 0.7f;
    s_panel.set(data);
    sim_refresh_us();
    data.meters.signal += 1.0f / 30;
    measure("large S meter, one dot", data, half::kLargePitch * kMeterBarHeight);
    data.clock = "11:26:35";
    measure("clock, next second", data, 600 * kClockArea);
    data.filter.graph.low_hz = 300;
    data.filter.width_text = "2.5k";
    measure("low cut, one step", data, 3500);

    ui::TurnedValue value = {"RF POWER", "PWR", "95 W", Track::Level, 90 / 95.0f, Judge::Swr, {{{"5", 0}, {"100", 1}}}};
    constexpr double kWholeHalf = (half::kArea.w + 1) * (half::kArea.h + 3);
    data.turned = &value;
    measure("a value opens", data, kWholeHalf);
    value.text = "90 W";
    value.fraction = 85 / 95.0f;
    measure("value, one step", data, 3100);  // All of the value, and the place of the marker
    data.turned = nullptr;
    measure("a value closes", data, kWholeHalf);

    data.radio = Radio::Transmit;
    measure("receive to transmit", data, 1e9);
    data.meters.power = data.meters.alc = data.meters.swr = 1;
    measure("large meters, full swing", data, kLargeBar + 2 * kLongBar);
    data.meters.power = data.meters.alc = data.meters.swr = 0;
    measure("large meters, back to zero", data, kLargeBar + 2 * kLongBar);
    data.meters.high_swr = true;
    measure("high SWR", data, kMeterNameWidth * kMeterBarHeight + 50);
    data.processor = true;
    measure("PROC on", data, kFrameLimit);
    data.meters.power = data.meters.alc = data.meters.compression = data.meters.swr = 1;
    measure("large meters with PROC, full swing", data, kLargeBar + kLongBar + 2 * kShortBar);
    data.turned = &value;
    measure("a value opens on transmit", data, kUpperLine);
    value.judge = Judge::Alc;
    measure("another value turns", data, kLowerLine);
    data = transmit();
    measure("to three meters", data, 1e9);
}

// Goes through many states, some of them small steps, and compares each with the same state drawn from nothing
void check_nothing_old_stays() {
    static constexpr const char *kClocks[] = {"11:26:34", "11:26:35", "12:00:00", "07:41:11"};
    static constexpr const char *kWidths[] = {"2.6k", "500", "50", "1.1k"};
    static constexpr ui::TurnedValue kTurned[] = {
        {"RF POWER", "PWR", "100 W", Track::Level, 1, Judge::Swr, {{{"5", 0}, {"100", 1}}}},
        {"RF POWER", "PWR", "5 W", Track::Level, 0, Judge::Alc, {{{"5", 0}, {"50", 0.5f}, {"100", 1}}}},
        {"RIT/XIT OFFSET", "OFFSET", "\xE2\x88\x92" "9990 Hz", Track::Offset, 0.0005f, Judge::Compression, {}},
        {"RIT/XIT OFFSET", "OFFSET", "+120 Hz", Track::Offset, 0.506f},
        {"FILTER WIDTH", "WIDTH", "500 Hz", Track::None, 0},
    };
    uint32_t seed = 1;
    const auto random = [&](int count) {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<int>((seed >> 16) % static_cast<uint32_t>(count));
    };
    static constexpr const char *kValues[] = {"\xE2\x80\x93", "5 W", "100 W", ">3", "1.2"};
    TopPanelData data = receive();
    for (int step = 0; step < 600; step++) {
        for (int changes = 1 + random(3); changes > 0; changes--) {
            switch (random(17)) {
                case 0: data.radio = static_cast<Radio>(random(4)); data.remote_lost = random(2) != 0; break;
                case 1: data.radio = random(2) != 0 ? Radio::Transmit : Radio::Receive; break;
                case 2: data.processor = random(2) != 0; break;
                case 3: data.meters = {random(101) / 100.0f, random(101) / 100.0f, random(101) / 100.0f, random(101) / 100.0f,
                                       random(101) / 100.0f, random(101) / 100.0f, random(101) / 100.0f, random(2) != 0}; break;
                case 4: data.clock = kClocks[random(4)]; break;
                case 5: data.filter.width_text = kWidths[random(4)]; data.filter.name = random(2) != 0 ? 'A' : 'B'; break;
                case 6: data.filter.graph.low_hz = random(20) * 50 - 200; break;
                case 7: data.filter.graph.high_hz = data.filter.graph.low_hz - 50 + random(52) * 50; break;
                case 8: data.filter.graph.notch_hz = random(3) * random(1500); data.filter.graph.notch_wide = random(2) != 0;
                        data.filter.graph.notch_marked = random(2) != 0; break;
                case 9: data.filter.graph.solid = random(3) != 0; data.filter.graph.full_scale_hz = random(2) != 0 ? 3600 : 1800; break;
                case 13: data.filter.listening = random(2) != 0;
                         data.filter.graph.radio_low_hz = data.filter.listening ? random(10) * 100 - 200 : 0;
                         data.filter.graph.radio_high_hz = data.filter.listening ? 2000 + random(20) * 100 : -1; break;
                case 10: data.muted = random(2) != 0; data.macros_key = random(2) != 0; break;
                case 12: data.meters_at_top = random(2) != 0 ? ui::MetersAtTop::OneLarge : ui::MetersAtTop::Three;
                         s_panel.set_frequency_at_top(random(2) != 0); break;
                case 11: data.turned = random(2) != 0 ? &kTurned[random(5)] : nullptr; data.large_filter_open = random(2) != 0; break;
                case 14: data.beside.kind = random(2) != 0 ? ui::BesideFilter::LastTx : ui::BesideFilter::Signal; break;
                case 15: data.beside.history = next_second(data.beside.history, random(32) - 1); break;
                case 16: data.beside.power = kValues[random(3)]; data.beside.swr = kValues[random(5)]; break;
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
        // The meters alone, which must be the same as all of it with them
        const auto part = [&] { return random(101) / 100.0f; };
        data.meters = {part(), part(), part(), part(), part(), part(), part(), random(2) != 0};
        s_panel.set_meters(data.meters);
        sim_refresh_us();
        sim_reset_stats();
        s_panel.set(data);
        sim_refresh_us();
        check(sim_stats.pixels == 0, "the meters alone are not the same as with all else");
    }
    s_panel.set_frequency_at_top(false);
}

// The same data on a panel that is made now, on another screen. This catches pictures of the filter that were not made anew
std::vector<uint16_t> drawn_from_nothing(const TopPanelData &data) {
    lv_obj_t *shown = lv_screen_active(), *other = ui::create_screen();
    std::vector<uint16_t> result;
    {
        ui::TopPanel fresh;
        fresh.create(other, {});
        fresh.set(data);
        lv_screen_load(other);
        sim_refresh_us();
        result = picture();
        lv_screen_load(shown);
    }
    lv_obj_delete(other);
    sim_refresh_us();
    return result;
}

// Shows data on the panel that is there and checks the picture against a new one
std::vector<uint16_t> show_and_check(const TopPanelData &data, const char *what) {
    s_panel.set(data);
    sim_refresh_us();
    const auto changed = picture();
    check(changed == drawn_from_nothing(data), what);
    return changed;
}

// Filled and outline differ, and a change between them is the same as a new drawing
void check_filter_styles() {
    struct Case {
        const char *name;
        ui::FilterGraph::Values graph;
        bool transmit = false;  // Dimmed. Beside one large meter the filter is not there then
    };
    static constexpr Case kCases[] = {
        {"plain", {.low_hz = 200, .high_hz = 2800}},
        {"narrow", {.low_hz = 700, .high_hz = 750, .full_scale_hz = 1800}},
        {"notch", {.low_hz = 200, .high_hz = 2800, .notch_hz = 1150, .notch_marked = true}},
        {"wide notch at an edge", {.low_hz = 200, .high_hz = 2800, .notch_hz = 2750, .notch_wide = true}},
        {"notch in a narrow filter", {.low_hz = 750, .high_hz = 850, .full_scale_hz = 1800, .notch_hz = 800}},
        {"listening", {.low_hz = 500, .high_hz = 2000, .radio_low_hz = 100, .radio_high_hz = 3400}},
        {"listening with notch", {.low_hz = 300, .high_hz = 2700, .notch_hz = 1150, .radio_low_hz = 200, .radio_high_hz = 2800}},
        {"dimmed", {.low_hz = 200, .high_hz = 2800, .notch_hz = 1150}, true},
    };
    for (const auto meters : {ui::MetersAtTop::Three, ui::MetersAtTop::OneLarge}) {
        for (const Case &one : kCases) {
            if (one.transmit && meters == ui::MetersAtTop::OneLarge) continue;
            TopPanelData data = one.transmit ? transmit() : receive();
            data.meters_at_top = meters;
            data.filter.graph = one.graph;
            data.filter.listening = one.graph.radio_high_hz >= 0;
            s_panel.set(data);
            sim_refresh_us();
            const int before = s_failures;
            data.filter.graph.solid = false;
            const auto outline = show_and_check(data, "a change to the outline is not as a new drawing");
            data.filter.graph.solid = true;
            const auto solid = show_and_check(data, "a change to the filled filter is not as a new drawing");
            check(solid != outline, "the two filter styles look the same");
            if (s_failures > before) std::printf("  filter %s\n", one.name);
        }
    }
}

// The knobs of the filter, step by step in both styles: the notch across it, then the high cut down past the low cut
void check_filter_turns() {
    for (const auto meters : {ui::MetersAtTop::Three, ui::MetersAtTop::OneLarge}) {
        for (const bool solid : {true, false}) {
            TopPanelData data = receive();
            data.meters_at_top = meters;
            data.filter.graph = {.low_hz = 200, .high_hz = 2800, .notch_marked = true, .solid = solid};
            const int before = s_failures;
            for (int notch = 50; notch <= 3100; notch += 50) {
                data.filter.graph.notch_hz = notch;
                show_and_check(data, "a step of the notch is not as a new drawing");
                if (s_failures > before) break;
            }
            data.filter.graph.notch_hz = 250;
            for (int high = 2800; high >= 200; high -= 50) {
                data.filter.graph.high_hz = high;
                show_and_check(data, "a step of the high cut is not as a new drawing");
                if (s_failures > before) break;
            }
        }
    }
}

// Both figures of the narrowest filters, wherever they are: inside the graph and with room between them
void check_filter_figures(ui::MetersAtTop meters, float x, float width, float y) {
    const uint16_t *pixels = sim_pixels();
    const auto ink = [&](int column) {
        for (int row = ui::px(y - 6); row <= ui::px(y + 6); row++) {
            if (pixels[row * ui::kScreenWidthPx + column] != lv_color_to_u16(ui::color::kPanel)) return true;
        }
        return false;
    };
    TopPanelData data = receive();
    data.meters_at_top = meters;
    float least = 1000;
    for (const int full_scale : {1800, 3600, 5000}) {
        for (int low = 0; low <= full_scale; low += 50) {
            for (const int wide : {0, 50, 100, 500}) {
                data.filter.graph = {.low_hz = low, .high_hz = std::min(low + wide, full_scale), .full_scale_hz = full_scale};
                s_panel.set(data);
                sim_refresh_us();
                int last = -1, gap = 0;
                bool inside = true;
                for (int column = ui::px(x - 14); column < ui::px(x + width + 12); column++) {
                    if (!ink(column)) continue;
                    inside &= column >= ui::px(x - 1) && column <= ui::px(x + width + 1);
                    if (last >= 0) gap = std::max(gap, column - last - 1);
                    last = column;
                }
                least = std::min(least, gap / ui::kScale);
                check(inside, "a figure of the filter is outside its graph");
            }
        }
    }
    std::printf("the figures of the filter are at least %.1f apart\n", least);
    check(least >= 8, "the figures of a narrow filter are too close");
}

// Without known edges only the base line is there, and it ends with the scale
void check_base_line_of_unknown_filter(ui::MetersAtTop meters, float x, float width, float y) {
    TopPanelData data = receive();
    data.meters_at_top = meters;
    data.filter.graph = {};
    s_panel.set(data);
    sim_refresh_us();
    const uint16_t *row = sim_pixels() + (ui::px(y + ui::top_layout::kMeterBarHeight) - 1) * ui::kScreenWidthPx;
    const auto drawn = [&](float at) { return row[ui::px(at)] != lv_color_to_u16(ui::color::kPanel); };
    check(drawn(x + 2) && drawn(x + width - 3), "the base line is missing");
    check(!drawn(x - 4) && !drawn(x + width + 3), "the base line goes past the scale");
}

// A narrow filter must be seen on both sides of a notch in its middle
void check_notch_in_narrow_filter(ui::MetersAtTop meters, float x, float width, float y, float height) {
    const uint16_t *pixels = sim_pixels();
    // Pixels of the shape left and right of the middle of the filter
    struct Sides {
        int left = 0, right = 0;
    };
    const auto shape = [&](float middle) {
        Sides sides;
        // Without the base line, which is there with and without a filter
        for (int row = ui::px(y); row < ui::px(y + height - ui::FilterGraph::kBaseLine); row++) {
            for (int column = ui::px(x); column < ui::px(x + width); column++) {
                if (pixels[row * ui::kScreenWidthPx + column] == lv_color_to_u16(ui::color::kPanel)) continue;
                (column < ui::px(middle) ? sides.left : sides.right)++;
            }
        }
        return sides;
    };
    TopPanelData data = receive();
    data.meters_at_top = meters;
    for (const bool solid : {true, false}) {
        for (const int wide : {100, 150, 250, 500}) {
            constexpr int kPitch = 800, kFullScale = 1800;
            data.filter.graph = {.low_hz = kPitch - wide / 2, .high_hz = kPitch + wide / 2, .full_scale_hz = kFullScale, .solid = solid};
            const float middle = x + width * kPitch / kFullScale;
            s_panel.set(data);
            sim_refresh_us();
            const Sides whole = shape(middle);
            data.filter.graph.notch_hz = kPitch;
            data.filter.graph.notch_wide = true;
            s_panel.set(data);
            sim_refresh_us();
            const Sides cut = shape(middle);
            std::printf("notch in %d Hz, %s: %d + %d of %d + %d pixels stay\n", wide, solid ? "filled" : "outline", cut.left,
                        cut.right, whole.left, whole.right);
            check(cut.left + cut.right < whole.left + whole.right, "the notch is not seen");
            check(2 * cut.left >= whole.left && 2 * cut.right >= whole.right, "the notch hides a narrow filter");
        }
    }
}

// On transmit the track is beside the value: the marker at full scale must not look like a part of the value
void check_room_before_value() {
    const uint16_t *line = sim_pixels() + ui::px(ui::main_layout::kFirstLineY) * ui::kScreenWidthPx;
    TopPanelData data = transmit();
    data.meters_at_top = ui::MetersAtTop::OneLarge;
    for (const char *text : {"100 W", "100%", "60 WPM", "20 ms", "MUTED"}) {
        const ui::TurnedValue value = {"CW SPEED", "SPEED", text, Track::Level, 1};
        data.turned = &value;
        s_panel.set(data);
        sim_refresh_us();
        int marker_end = 0;
        for (int x = ui::px(half::kRightX); x < ui::px(kRightEdge); x++) {
            if (line[x] == lv_color_to_u16(ui::color::kOn)) marker_end = x + 1;
        }
        const float room = kRightEdge - ui::text_width(text, ui::TextSize::k28) - marker_end / ui::kScale;
        std::printf("%.1f between the track and %s\n", room, text);
        check(room >= 15, "the track is too close to the value");
    }
}

int s_filter_opened = 0, s_settings_opened = 0, s_macros_opened = 0;

// The finger goes down in logical units. Returns after the press only, or after the release too
void press(float x, float y, bool release) {
    sim_touch(true, ui::px(x), ui::px(y));
    sim_run(60);
    if (!release) return;
    sim_touch(false, ui::px(x), ui::px(y));
    sim_run(60);
}

void check_touch() {
    constexpr float kFilterLeft = kFilterX - 8, kFilterRight = kFilterLeft + kFilterWidth + 16;
    s_panel.set(receive());
    press(kFilterLeft + 1, kRuleY - 4, false);
    check(s_filter_opened == 1, "the filter must answer on press, in its lower left corner");
    press(kFilterRight - 2, 2, true);
    check(s_filter_opened == 1, "a finger that slides must not press again");
    press(kFilterRight - 2, 2, true);
    check(s_filter_opened == 2, "upper right corner of the filter");
    press(kFilterLeft - 2, 50, true);
    press(kFilterRight + 2, 50, true);
    press(kFilterLeft + 50, kRuleY, true);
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

// The filter and the gear have other places beside one large meter
void check_touch_with_large_meter() {
    s_filter_opened = s_settings_opened = 0;
    constexpr float kFilterLeft = half::kRightX - 8, kGearLeft = half::kGearX - 11;
    TopPanelData data = receive();
    data.meters_at_top = ui::MetersAtTop::OneLarge;
    s_panel.set(data);
    press(kFilterLeft + 1, kRuleY - 4, true);
    press(kFilterLeft + half::kBesideFilterWidth + 14, 2, true);
    check(s_filter_opened == 2, "the corners of the filter beside one large meter");
    press(half::kBesideLineX, 60, true);
    press(half::kBesideX + 10, 60, true);
    press(kRightEdge - 4, 2, true);
    data.beside.kind = ui::BesideFilter::LastTx;
    s_panel.set(data);
    press(kRightEdge - 4, 60, true);
    check(s_filter_opened == 2 && s_settings_opened == 0, "the block beside the filter takes no touch");
    press(kGearLeft + 2, 2, true);
    press(kGearLeft + 53, 52, true);
    check(s_settings_opened == 2, "the gear beside one large meter");
    press(kGearLeft - 2, 30, true);
    press(kGearLeft + 57, 30, true);
    press(kFilterX + 20, 120, true);
    check(s_filter_opened == 2 && s_settings_opened == 2, "nothing answers at the places of the other form");
    ui::TurnedValue value = {"RF POWER", "PWR", "95 W", Track::Level, 90 / 95.0f};
    data.turned = &value;
    s_panel.set(data);
    press(half::kRightX + 60, 60, true);
    check(s_filter_opened == 2, "no filter where a value turns");
    value.track = Track::None;
    s_panel.set(data);
    press(half::kRightX + 60, 60, true);
    check(s_filter_opened == 3, "the filter stays beside a value that is a place in it");
    s_filter_opened = 2;
    data.turned = nullptr;
    data.meters_at_top = ui::MetersAtTop::Three;
    s_panel.set(data);
    press(ui::kWidth - 20, 20, true);
    press(ui::top_layout::kFilterX + 20, 50, true);
    check(s_filter_opened == 3 && s_settings_opened == 3, "back with three meters the old places answer");
}

// All that the data marks to be drawn again, as one area in pixels. Empty when it marks nothing
lv_area_t s_marked;
bool s_marking = false;

lv_area_t marked(const TopPanelData &data) {
    sim_refresh_us();
    s_marked = {10000, 10000, -1, -1};
    s_marking = true;
    s_panel.set(data);
    s_marking = false;
    sim_refresh_us();
    return s_marked;
}

void add_marked(lv_event_t *event) {
    if (!s_marking) return;
    const auto &area = *static_cast<const lv_area_t *>(lv_event_get_param(event));
    s_marked = {std::min(s_marked.x1, area.x1), std::min(s_marked.y1, area.y1), std::max(s_marked.x2, area.x2),
                std::max(s_marked.y2, area.y2)};
}

bool within(const lv_area_t &area, const ui::Rect &limit) {
    const lv_area_t most = ui::to_px(limit);
    return area.x2 >= 0 && area.x1 >= most.x1 && area.y1 >= most.y1 && area.x2 <= most.x2 && area.y2 <= most.y2;
}

// A new second of the history draws its bars only: not the title, not the filter and not the meter
void check_redraw_of_the_block() {
    constexpr ui::Rect kBars = {half::kBesideX, 41, half::kBesideWidth, half::kFootY - 41};
    constexpr ui::Rect kBlock = {half::kBesideX - 2, 0, half::kBesideWidth + 4, half::kFootY + 3};
    TopPanelData data = receive();
    data.meters_at_top = ui::MetersAtTop::OneLarge;
    data.beside.history = last_minute();
    s_panel.set(data);

    data.beside.history = next_second(data.beside.history, 20);
    check(within(marked(data), kBars), "a new second draws more than the bars");
    data.beside.history = next_second(data.beside.history, 4);
    measure("a new second of the history", data, (kBars.w + 1) * (kBars.h + 1));
    data.beside.history.back() = 25;
    constexpr float kBar = half::kBesideWidth / half::kHistoryColumns;
    check(within(marked(data), {kRightEdge - kBar, 41, kBar, half::kFootY - 41}), "one other bar draws more than that bar");
    History low = {};
    data.beside.history = low;
    s_panel.set(data);
    low.back() = 5;
    data.beside.history = low;
    check(within(marked(data), {kRightEdge - kBar, half::kFootY - 13, kBar, 13}), "a low bar draws more than its height");
    // Empty and no signal look the same
    data.beside.history.front() = -1;
    check(marked(data).x2 < 0, "a column that looks the same is drawn again");

    data.beside.kind = ui::BesideFilter::LastTx;
    show_and_check(data, "a change to LAST TX is not as a new drawing");
    data.beside.history = last_minute();
    check(marked(data).x2 < 0, "the history draws while LAST TX is shown");
    data.beside.power = "95 W";
    data.beside.swr = "1.2";
    check(within(marked(data), kBlock), "new values of LAST TX draw outside the block");
    show_and_check(data, "the values of LAST TX are not as in a new drawing");
    data.beside.power = "5 W";
    measure("another power of LAST TX", data, 2000);
    data.beside.kind = ui::BesideFilter::Signal;
    show_and_check(data, "a change back to SIGNAL is not as a new drawing");
}

// On transmit, beside a value with a track and without the link, nothing of the block is left, and then it is back
void check_block_gone_and_back() {
    const uint16_t *pixels = sim_pixels();
    const auto line_shown = [&] {
        return pixels[ui::px(60) * ui::kScreenWidthPx + ui::px(half::kBesideLineX)] == lv_color_to_u16(ui::color::kLine);
    };
    static constexpr ui::TurnedValue kTracked = {"RF POWER", "PWR", "95 W", Track::Level, 90 / 95.0f};
    static constexpr ui::TurnedValue kLone = {"LOW CUT", "LO CUT", "200 Hz", Track::None};
    for (const auto kind : {ui::BesideFilter::Signal, ui::BesideFilter::LastTx}) {
        TopPanelData data = receive();
        data.meters_at_top = ui::MetersAtTop::OneLarge;
        data.beside = {.kind = kind, .history = last_minute(), .power = "95 W", .swr = "1.2"};
        const auto before = show_and_check(data, "the block is not as in a new drawing");
        check(line_shown(), "no line beside the filter");
        for (int away = 0; away < 3; away++) {
            TopPanelData other = data;
            if (away == 0) other.radio = Radio::Transmit;
            if (away == 1) other.turned = &kTracked;
            if (away == 2) other.radio = Radio::NoLink;
            const auto without = show_and_check(other, "without the block is not as a new drawing");
            check(!line_shown(), "the line stays without the block");
            other.beside = {.kind = kind == ui::BesideFilter::Signal ? ui::BesideFilter::LastTx : ui::BesideFilter::Signal,
                            .history = {}, .power = "5 W", .swr = ">3"};
            check(marked(other).x2 < 0, "the hidden block draws");
            check(picture() == without, "something of the block stays");
            check(show_and_check(data, "the block does not come back as a new drawing") == before, "the block is another one");
        }
        // A place in the filter is shown above the block, which stays
        TopPanelData lone = data;
        lone.turned = &kLone;
        show_and_check(lone, "a value above the block is not as a new drawing");
        check(line_shown(), "the block is gone beside a value without a track");
        check(show_and_check(data, "a value above the block does not leave") == before, "the title does not come back");
    }
}

// The word F-KEYS stands between the clock and the gear
void check_touch_of_the_macros() {
    constexpr float kRight = half::kGearX - 11, kClockEnd = half::kClockX + ui::top_layout::kClockWidth;
    TopPanelData data = receive();
    data.meters_at_top = ui::MetersAtTop::OneLarge;
    s_macros_opened = s_settings_opened = 0;
    const auto tap_word = [&] { press((kClockEnd + kRight) / 2, 30, true); };
    s_panel.set(data);
    tap_word();
    check(s_macros_opened == 0, "F-KEYS that is not there");
    data.macros_key = true;
    s_panel.set(data);
    tap_word();
    press(kClockEnd - 2, 30, true);
    check(s_macros_opened == 1 && s_settings_opened == 0, "F-KEYS, and not the clock");
    press(kRight + 2, 30, true);
    check(s_macros_opened == 1 && s_settings_opened == 1, "the gear beside F-KEYS");
    data.radio = Radio::Transmit;
    s_panel.set(data);
    tap_word();
    check(s_macros_opened == 2, "on transmit F-KEYS answers: it can say why it does not open");
    data.radio = Radio::NoLink;
    s_panel.set(data);
    tap_word();
    data.radio = Radio::Receive;
    data.strip_open = true;
    s_panel.set(data);
    tap_word();
    check(s_macros_opened == 2, "F-KEYS without the link or behind a strip");
    data.strip_open = false;
    data.meters_at_top = ui::MetersAtTop::Three;
    s_panel.set(data);
    tap_word();
    check(s_macros_opened == 2, "F-KEYS beside three meters");
}
}  // namespace

int main() {
    lv_display_t *display = start_display();
    lv_obj_t *screen = ui::create_screen();
    lv_screen_load(screen);
    s_panel.create(screen, {.open_filter = {[](void *) { s_filter_opened++; }, nullptr},
                            .open_settings = {[](void *) { s_settings_opened++; }, nullptr},
                            .open_macros = {[](void *) { s_macros_opened++; }, nullptr}});
    lv_display_add_event_cb(display, add_marked, LV_EVENT_INVALIDATE_AREA, nullptr);
    sim_refresh_us();
    measure_updates();
    measure_large_meter();
    check_redraw_of_the_block();
    check_block_gone_and_back();
    check_nothing_old_stays();
    check_filter_styles();
    check_filter_turns();
    check_filter_figures(ui::MetersAtTop::Three, kFilterX, kFilterWidth, kLastMeterY - ui::FilterGraph::kFigureRise);
    check_filter_figures(ui::MetersAtTop::OneLarge, half::kRightX, half::kBesideFilterWidth, half::kScaleY);
    check_base_line_of_unknown_filter(ui::MetersAtTop::Three, kFilterX, kFilterWidth, kLastMeterY);
    check_base_line_of_unknown_filter(ui::MetersAtTop::OneLarge, half::kRightX, half::kBesideFilterWidth, half::kMeterY);
    check_notch_in_narrow_filter(ui::MetersAtTop::Three, kFilterX, kFilterWidth, kLastMeterY, kMeterBarHeight);
    check_notch_in_narrow_filter(ui::MetersAtTop::OneLarge, half::kRightX, half::kBesideFilterWidth, half::kMeterY,
                                 kMeterBarHeight);
    check_room_before_value();
    check_touch();
    check_touch_with_large_meter();
    check_touch_of_the_macros();
    std::printf("%zu bytes for the panel, %d failures\n", sizeof s_panel, s_failures);
    return s_failures == 0 ? 0 : 1;
}
