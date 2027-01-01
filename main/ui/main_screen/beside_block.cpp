#include "main_screen/beside_block.h"

#include <algorithm>

#include "main_screen/meter_marks.h"

namespace ui {
namespace {
using namespace top_layout;
using main_layout::kFirstLineY;

constexpr Rect kArea = {half::kBesideX, half::kTopY, half::kBesideWidth, half::kFootY - half::kTopY};
constexpr TextStyle kTitle = {.size = TextSize::k18, .color = color::kIdle, .weight = Weight::Wide};
constexpr TextStyle kAtRight = {.size = TextSize::k18, .color = color::kIdle, .align = Align::Right, .weight = Weight::Wide};
constexpr TextStyle kValue = {.size = TextSize::k22, .align = Align::Right, .weight = Weight::Wide};
// The last row is on the line of the S meter
constexpr float kPowerY = half::kRowY - 42, kSwrY = half::kRowY;
constexpr float kValueWidth = half::kBesideWidth / 2;

// The bars of the history, in pixels: one after the other with one pixel between, the last one at the right edge
constexpr float kBarsTop = 41;
constexpr int kLeftPx = px(half::kBesideX), kFootPx = px(half::kFootY), kHeightPx = kFootPx - px(kBarsTop);
constexpr int kDots = 30, kBlue = meter_marks::kSignalBlue;  // As the S meter
static_assert(kDots == SegmentMeter::kDots);
constexpr int kDashPx = kWide ? 5 : 3, kDashHeightPx = kWide ? 2 : 1;  // Of the line at S9

constexpr int top_of(int dots) { return kFootPx - (dots * kHeightPx + kDots / 2) / kDots; }
constexpr int height_of(int dots) { return std::clamp(dots, 0, kDots); }
}  // namespace

void BesideBlock::create(lv_obj_t *parent) {
    create_part(parent, kArea);
    power_.create(parent, kRightEdge, kPowerY, kValueWidth, kValue);
    swr_.create(parent, kRightEdge, kSwrY, kValueWidth, kValue);
    lv_obj_set_hidden(power_.obj(), true);
    lv_obj_set_hidden(swr_.obj(), true);
}

void BesideBlock::set(const Values &values) {
    const bool other = values.kind != kind_;
    if (other) {
        kind_ = values.kind;
        lv_obj_set_hidden(power_.obj(), kind_ != BesideFilter::LastTx);
        lv_obj_set_hidden(swr_.obj(), kind_ != BesideFilter::LastTx);
        redraw();
    }
    power_.set(values.power);
    swr_.set(values.swr);
    if (values.history == history_) return;
    if (!other && kind_ == BesideFilter::Signal) redraw_history(values.history);
    history_ = values.history;
}

// Only the columns that look different, up to the highest of their bars before and after
void BesideBlock::redraw_history(const History &next) {
    int first = -1, last = -1, highest = 0;
    for (int i = 0; i < static_cast<int>(next.size()); i++) {
        const int before = height_of(history_[i]), now = height_of(next[i]);
        if (before == now) continue;
        if (first < 0) first = i;
        last = i;
        highest = std::max({highest, before, now});
    }
    if (first < 0) return;
    const float left = (kLeftPx + first * half::kHistoryBarPx) / kScale;
    const float top = top_of(highest) / kScale;
    redraw({left, top, (last + 1 - first) * half::kHistoryBarPx / kScale, half::kFootY - top});
}

void BesideBlock::draw(Painter &painter) const {
    if (kind_ == BesideFilter::LastTx) {
        painter.text("LAST TX", half::kBesideX, kFirstLineY, kTitle);
        painter.text("POWER", half::kBesideX, kPowerY, kTitle);
        painter.text("SWR", half::kBesideX, kSwrY, kTitle);
        return;
    }
    painter.text("SIGNAL", half::kBesideX, kFirstLineY, kTitle);
    painter.text("1 min", kRightEdge, kFirstLineY, kAtRight);
    draw_history(painter);
}

void BesideBlock::draw_history(Painter &painter) const {
    const int s9 = top_of(kBlue);
    for (int x = kLeftPx; x < px(kRightEdge); x += 2 * kDashPx) {
        painter.rect_px({x, s9, std::min(x + kDashPx, px(kRightEdge)) - 1, s9 + kDashHeightPx - 1}, color::kUnlit);
    }
    for (int i = 0; i < static_cast<int>(history_.size()); i++) {
        const int dots = height_of(history_[i]);
        if (dots == 0) continue;
        const int x1 = kLeftPx + i * half::kHistoryBarPx + 1, x2 = x1 + half::kHistoryBarPx - 2;
        painter.rect_px({x1, top_of(std::min(dots, kBlue)), x2, kFootPx - 1}, color::kMeasure);
        if (dots > kBlue) painter.rect_px({x1, top_of(dots), x2, s9 - 1}, color::kTransmit);
    }
}

}  // namespace ui
