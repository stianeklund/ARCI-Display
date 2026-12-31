#include "widgets/segment_meter.h"

namespace ui {
namespace {
constexpr float kGap = 2;
}  // namespace

lv_color_t meter_text_color(MeterUse use) {
    switch (use) {
        case MeterUse::Measuring: return color::kValue;
        case MeterUse::Resting: return color::kIdle;
        case MeterUse::NoLink: break;
    }
    return color::kOff;
}

void SegmentMeter::create(lv_obj_t *parent, const Name &name, const Rect &row, int segments, int last_blue_dot) {
    name_ = name;
    row_ = row;
    name_area_ = {row.x, row.y, name.width, row.h};
    segments_ = segments;
    const int dots_each = kDots / segments;
    first_red_ = (last_blue_dot + dots_each - 1) / dots_each;
    bar_px_ = px(row.x + name.width);
    pitch_px_ = (px(row.x + row.w) - bar_px_) / segments;
    create_part(parent, row);
}

// Whole dots first: a half segment could be rounded either way
int SegmentMeter::lit_segments(float fraction) const {
    const int dots = floor_px(fraction * kDots + 0.5f), dots_each = kDots / segments_;
    return (dots + dots_each - 1) / dots_each;
}

int SegmentMeter::left_px(int segment) const { return bar_px_ + segment * pitch_px_ + px(kGap / 2); }

lv_area_t SegmentMeter::area_px(int first, int last) const {
    return {left_px(first), px(row_.y), left_px(last + 1) - px(kGap) - 1, px(row_.y + row_.h) - 1};
}

void SegmentMeter::set(const Values &values) {
    Lit lit;
    if (values.use == MeterUse::Measuring) {
        lit.count = lit_segments(values.fraction);
        const int peak = lit_segments(values.peak) - 1;
        if (peak >= lit.count) lit.peak = peak;
    }
    if (lit.count != lit_.count || lit.peak != lit_.peak) {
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
    }
    if (values.use != use_ || values.warning != warning_) {
        use_ = values.use;
        warning_ = values.warning;
        redraw(name_area_);
    }
}

void SegmentMeter::draw(Painter &painter) const {
    if (painter.visible(to_px(name_area_))) {
        const lv_color_t color = use_ == MeterUse::Measuring && warning_ ? color::kTransmit : meter_text_color(use_);
        painter.text(name_.text, row_.x, row_.y + row_.h / 2, {.size = name_.size, .color = color});
    }
    const lv_area_t &clip = painter.clip();
    const int top = px(row_.y), bottom = px(row_.y + row_.h) - 1;
    if (top > clip.y2 || bottom < clip.y1 || clip.x2 < bar_px_) return;
    const int first = clip.x1 > bar_px_ ? std::max<int>(0, (clip.x1 - bar_px_) / pitch_px_) : 0;
    const int last = std::min<int>(segments_ - 1, (clip.x2 - bar_px_) / pitch_px_);
    const int gap = px(kGap);
    const int half_gap = px(kGap / 2);
    for (int i = first; i <= last; i++) {
        const int x1 = bar_px_ + i * pitch_px_ + half_gap;
        const int x2 = bar_px_ + (i + 1) * pitch_px_ + half_gap - gap - 1;
        painter.rect_px({x1, top, x2, bottom},
                        !lit_.on(i) ? color::kUnlit : i >= first_red_ ? color::kTransmit : color::kMeasure);
    }
}

}  // namespace ui
