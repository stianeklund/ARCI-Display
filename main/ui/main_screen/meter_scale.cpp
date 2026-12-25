#include "main_screen/meter_scale.h"

#include <algorithm>

#include "theme/icons.h"

namespace ui {
namespace {
constexpr TextSize kSize = TextSize::k16;
constexpr float kLeastGap = 8;
constexpr float kLineHeight = 14;
}  // namespace

void MeterScale::create(lv_obj_t *parent, const Mark *marks, size_t count, float x, float y, float width, float hot_from) {
    y_ = y;
    float end = -kLeastGap;
    for (size_t i = 0; i < count && count_ < kMaxMarks; i++) {
        const Mark &mark = marks[i];
        const float half = (mark.text != nullptr ? text_width(mark.text, kSize) : infinity_width(kSize)) / 2;
        const float centre = std::min(x + width - half, x + mark.at * width);
        if (centre - half < end + kLeastGap) continue;
        end = centre + half;
        figures_[count_++] = {mark.text, centre, mark.at > hot_from + 0.001f};
        if (mark.text == nullptr) make_infinity(infinity_, centre, y, kSize);
    }
    create_part(parent, {x, y - kLineHeight / 2, width, kLineHeight});
}

void MeterScale::set_dimmed(bool dimmed) {
    if (dimmed == dimmed_) return;
    dimmed_ = dimmed;
    redraw();
}

void MeterScale::draw(Painter &painter) const {
    for (size_t i = 0; i < count_; i++) {
        const Figure &figure = figures_[i];
        const lv_color_t color = dimmed_ ? color::kOff : figure.hot ? color::kTransmit : color::kValue;
        if (figure.text == nullptr) {
            painter.mask(infinity_, color);
        } else {
            painter.text(figure.text, figure.x, y_, {.size = kSize, .color = color, .align = Align::Center});
        }
    }
}

}  // namespace ui
