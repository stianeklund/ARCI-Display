#include "main_screen/meter_scale.h"

#include "theme/icons.h"

namespace ui {
namespace {
constexpr TextSize kSize = TextSize::k22;
constexpr float kLineHeight = static_cast<float>(kSize) - 2;
constexpr float kSideRoom = 8;  // For a figure near the end of the bar
}  // namespace

void MeterScale::create(lv_obj_t *parent, const Mark *marks, size_t count, float x, float y, float width, float hot_from) {
    y_ = y;
    for (size_t i = 0; i < count && count_ < kMaxMarks; i++) {
        const Mark &mark = marks[i];
        const float half = (mark.text != nullptr ? text_width(mark.text, kSize) : infinity_width(kSize)) / 2;
        const float centre = mark.at <= 0 ? x + half : mark.at < 1 ? x + mark.at * width : x + width - half;
        figures_[count_++] = {mark.text, centre, mark.at > hot_from + 0.001f};
        if (mark.text == nullptr) make_infinity(infinity_, centre, y, kSize);
    }
    create_part(parent, {x, y - kLineHeight / 2, width + kSideRoom, kLineHeight});
}

void MeterScale::set(MeterUse use) {
    if (use == use_) return;
    use_ = use;
    redraw();
}

void MeterScale::draw(Painter &painter) const {
    for (size_t i = 0; i < count_; i++) {
        const Figure &figure = figures_[i];
        const lv_color_t color = use_ == MeterUse::Measuring && figure.hot ? color::kTransmit : meter_text_color(use_);
        if (figure.text == nullptr) {
            painter.mask(infinity_, color);
        } else {
            painter.text(figure.text, figure.x, y_, {.size = kSize, .color = color, .align = Align::Center});
        }
    }
}

}  // namespace ui
