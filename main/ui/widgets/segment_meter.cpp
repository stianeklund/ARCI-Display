#include "widgets/segment_meter.h"

#include <algorithm>
#include <cmath>

namespace ui {
namespace {
constexpr float kSegmentPitch = 7;  // About, the bar holds a whole number
constexpr float kGap = 2;

constexpr int rounded(float v) { return floor_px(v + 0.5f); }
int16_t pixel(double v) { return static_cast<int16_t>(std::floor(v * kScale + 0.5)); }
// Rows are placed on whole units or on thirds of them, which a float does not hold exactly
double whole_thirds(float v) { return std::round(v * 3.0) / 3; }
}  // namespace

void SegmentMeter::create(lv_obj_t *parent, const char *name, const Rect &row, float name_width, float hot_from) {
    name_ = name;
    row_ = row;
    name_area_ = {row.x, row.y, name_width, row.h};
    const float width = row.w - name_width;
    segments_ = std::min(rounded(width / kSegmentPitch), kMaxSegments);
    hot_ = rounded(hot_from * segments_);
    // Some edges are on half a pixel. Double and this order of steps round them to the same side as the mockup
    const double x = whole_thirds(row.x) + name_width, pitch = whole_thirds(width) / segments_;
    for (int i = 0; i < segments_; i++) {
        const double left = x + i * pitch + kGap / 2;
        positions_[i] = {pixel(left), pixel(left + (pitch - kGap))};
    }
    create_part(parent, row);
}

lv_area_t SegmentMeter::area_px(int first, int last) const {
    return {positions_[first].left, px(row_.y), positions_[last].right - 1, px(row_.y + row_.h) - 1};
}

void SegmentMeter::set(const Values &values) {
    Lit lit;
    if (!values.dimmed) {
        lit.count = rounded(values.fraction * segments_);
        const int peak = values.peak > 0 ? rounded(values.peak * segments_) - 1 : -1;
        if (peak >= lit.count) lit.peak = peak;
    }
    int first = -1, last = -1;
    for (int i = 0; i < segments_; i++) {
        if (lit.on(i) == lit_.on(i)) continue;
        if (first < 0) first = i;
        last = i;
    }
    lit_ = lit;
    if (first >= 0) {
        const lv_area_t changed = area_px(first, last);
        lv_obj_invalidate_area(obj(), &changed);
    }
    if (values.dimmed != dimmed_ || values.warning != warning_) {
        dimmed_ = values.dimmed;
        warning_ = values.warning;
        redraw(name_area_);
    }
}

void SegmentMeter::draw(Painter &painter) const {
    if (painter.visible(to_px(name_area_))) {
        const lv_color_t color = dimmed_ ? color::kOff : warning_ ? color::kTransmit : color::kValue;
        painter.text(name_, row_.x, row_.y + row_.h / 2, {.size = TextSize::k18, .color = color});
    }
    for (int i = 0; i < segments_; i++) {
        const auto [left, right] = positions_[i];
        painter.rect({left / kScale, row_.y, (right - left) / kScale, row_.h},
                     !lit_.on(i) ? color::kUnlit : i >= hot_ ? color::kTransmit : color::kMeasure);
    }
}

}  // namespace ui
