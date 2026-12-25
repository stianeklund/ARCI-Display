// Every value the radio can report, 0 to 30 dots, on every meter: the segments that are lit, their width and colour.
// Also that every figure of the scales is there, with room beside it.
#include <cstdio>

#include "main_screen/top_layout.h"
#include "main_screen/top_panel.h"
#include "screen.h"

namespace {
using namespace ui::top_layout;
using Mode = ui::RadioState;

constexpr int kDots = 30;
constexpr float kLeastFigureGap = 5;

ui::TopPanel s_panel;
int s_failures = 0;

void check(bool good, const char *what, int dots) {
    if (good) return;
    std::printf("FAILED: %s, %d dots\n", what, dots);
    s_failures++;
}

uint16_t pixel(int x, int y) { return sim_pixels()[y * ui::kScreenWidthPx + x]; }

struct Bar {
    int blue = 0, red = 0, unlit = 0;
    bool equal = true;     // All segments and all gaps are equally wide
    bool in_order = true;  // No unlit segment before a lit one, no red before blue
};

// The middle of each row of the three meters, and of the two beside the large one
constexpr float row_y(int row) { return kFirstMeterY + kMeterPitch * row + kMeterBarHeight / 2; }
constexpr float kLargeUpperY = half::kTopY + half::kMeterHeight / 2, kLargeLowerY = half::kMeterY + half::kMeterHeight / 2;

// Counts the segments between two places
Bar read_bar(float middle, float from, float to) {
    const int y = ui::px(middle);
    const uint16_t panel = lv_color_to_u16(ui::color::kPanel);
    Bar bar;
    int width = 0, start = -1;
    for (int x = ui::px(from); x < ui::px(to); x++) {
        if (pixel(x, y) == panel || (x > ui::px(from) && pixel(x - 1, y) != panel)) continue;
        int end = x;
        while (pixel(end, y) != panel) end++;
        if (start >= 0) bar.equal &= end - x == width && x - start == width + ui::px(2);
        width = end - x;
        start = x;
        const uint16_t color = pixel(x, y);
        if (color == lv_color_to_u16(ui::color::kMeasure)) {
            bar.in_order &= bar.red == 0 && bar.unlit == 0;
            bar.blue++;
        } else if (color == lv_color_to_u16(ui::color::kTransmit)) {
            bar.in_order &= bar.unlit == 0;
            bar.red++;
        } else {
            bar.unlit++;
        }
    }
    return bar;
}

void check_bar(const char *name, int dots, float y, float from, float to, int segments, int last_blue_dot) {
    const Bar bar = read_bar(y, from, to);
    const int each = kDots / segments, lit = (dots + each - 1) / each, blue = (last_blue_dot + each - 1) / each;
    check(bar.blue + bar.red == lit && bar.blue + bar.red + bar.unlit == segments, name, dots);
    check(bar.blue == (lit < blue ? lit : blue), name, dots);
    check(bar.equal && bar.in_order, name, dots);
}

// The number of figures above or below a bar and the least room between two of them
void check_figures(const char *name, float y, float bar_x, float bar_width, int count) {
    const uint16_t panel = lv_color_to_u16(ui::color::kPanel);
    int found = 0, last_ink = -1000;
    float least = 1000;
    for (int x = ui::px(bar_x) - 4; x < ui::px(bar_x + bar_width + 10); x++) {
        bool ink = false;
        for (int row = ui::px(y - 6); row <= ui::px(y + 6); row++) ink |= pixel(x, row) != panel;
        if (!ink) continue;
        const float gap = (x - last_ink - 1) / ui::kScale;
        if (gap > 4.5f) {
            found++;
            if (last_ink >= 0 && gap < least) least = gap;
        }
        last_ink = x;
    }
    std::printf("%s: %d figures, at least %.1f between them, the last ends %.1f after the bar\n", name, found, least,
                (last_ink + 1) / ui::kScale - bar_x - bar_width);
    check(found == count && least >= kLeastFigureGap, name, 0);
}

void check_large_meter() {
    constexpr float kLeft = half::kRightX + kMeterNameWidth, kShort = half::kShortPitch * kSegments / 2;
    constexpr float kAfterComp = half::kRightX + 60;  // Its name needs more room
    constexpr float kLargeEnd = kMargin + half::kLeftWidth;
    ui::TurnedValue value = {"PROC INPUT", "IN", "50", ui::TurnedValue::Track::Level, 0.5f};
    ui::TopPanelData data;
    data.meters_at_top = ui::MetersAtTop::OneLarge;
    const auto show = [&] {
        s_panel.set(data);
        sim_refresh_us();
    };
    for (int dots = 0; dots <= kDots; dots++) {
        const float level = static_cast<float>(dots) / kDots;
        data.meters = {.signal = level, .power = level, .alc = level, .compression = level, .swr = level};
        data.radio = Mode::Receive;
        show();
        check_bar("large S", dots, kLargeLowerY, kMargin, kLargeEnd, 30, 15);
        data.radio = Mode::Transmit;
        show();
        check_bar("large PWR", dots, kLargeLowerY, kMargin, kLargeEnd, 30, 18);
        check_bar("ALC beside it", dots, kLargeUpperY, kLeft, kRightEdge, 30, 21);
        check_bar("SWR beside it", dots, kLargeLowerY, kLeft, kRightEdge, 30, 15);
        data.processor = true;
        show();
        check_bar("short ALC", dots, kLargeUpperY, kLeft, kLeft + kShort, 15, 21);
        check_bar("short COMP", dots, kLargeUpperY, kRightEdge - kShort, kRightEdge, 15, 22);
        data.turned = &value;
        value.judge = ui::TurnedValue::Judge::Alc;
        show();
        check_bar("ALC below a value", dots, kLargeLowerY, kLeft, kLeft + kShort, 15, 21);
        check_bar("short SWR", dots, kLargeLowerY, kRightEdge - kShort, kRightEdge, 15, 15);
        value.judge = ui::TurnedValue::Judge::Compression;
        show();
        check_bar("COMP below a value", dots, kLargeLowerY, kAfterComp, kAfterComp + kShort, 15, 22);
        check_bar("short SWR beside COMP", dots, kLargeLowerY, kRightEdge - kShort, kRightEdge, 15, 15);
        data.turned = nullptr;
        data.processor = false;
    }
    show();
    check_figures("large power with its name", half::kScaleY, kMargin, half::kLeftWidth, 5);
    check_figures("SWR beside it", half::kScaleY, kLeft, half::kPitch * kSegments, 5);
    data.turned = &value;
    show();
    check_figures("short SWR", half::kScaleY, kRightEdge - kShort, kShort, 3);
    data.turned = nullptr;
    data.radio = Mode::Receive;
    show();
    check_figures("large S with its name", half::kScaleY, kMargin, half::kLeftWidth, 9);
}
}  // namespace

int main() {
    start_display();
    lv_obj_t *screen = ui::create_screen();
    lv_screen_load(screen);
    s_panel.create(screen, {});
    const float end = kMeterBarX + kMeterBarWidth, short_bar = (kMeterBarWidth - 60) / 2;
    for (int dots = 0; dots <= kDots; dots++) {
        const float value = static_cast<float>(dots) / kDots;
        ui::TopPanelData data;
        data.radio = Mode::Receive;
        data.meters = {.signal = value, .power = value, .alc = value, .compression = value, .swr = value};
        s_panel.set(data);
        sim_refresh_us();
        check_bar("S", dots, row_y(0), kMeterBarX, end, 30, 15);
        check_bar("ALC on receive", 0, row_y(1), kMeterBarX, end, 30, 21);
        data.radio = Mode::Transmit;
        s_panel.set(data);
        sim_refresh_us();
        check_bar("PWR", dots, row_y(0), kMeterBarX, end, 30, 18);
        check_bar("ALC", dots, row_y(1), kMeterBarX, end, 30, 21);
        check_bar("SWR", dots, row_y(2), kMeterBarX, end, 30, 15);
        data.processor = true;
        s_panel.set(data);
        sim_refresh_us();
        check_bar("ALC beside COMP", dots, row_y(1), kMeterBarX, kMeterBarX + short_bar, 15, 21);
        check_bar("COMP", dots, row_y(1), end - short_bar, end, 15, 22);
    }
    check_figures("power", kUpperFiguresY, kMeterBarX, kMeterBarWidth, 4);
    check_figures("SWR", kLowerFiguresY, kMeterBarX, kMeterBarWidth, 5);
    ui::TopPanelData receive;
    receive.radio = Mode::Receive;
    s_panel.set(receive);
    sim_refresh_us();
    check_figures("S", kUpperFiguresY, kMeterBarX, kMeterBarWidth, 8);
    check_large_meter();
    std::printf("segments of %.2f x %.0f, bar of %.0f, %d failures\n", kSegmentPitch, kMeterBarHeight, kMeterBarWidth, s_failures);
    return s_failures == 0 ? 0 : 1;
}
