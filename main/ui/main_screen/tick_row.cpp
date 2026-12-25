#include "main_screen/tick_row.h"

#include <algorithm>
#include <cstdio>

namespace ui {
namespace {
constexpr TextStyle kStyle = {.size = TextSize::k16, .color = color::kIdle, .align = Align::Center};
constexpr float kLineHeight = 16;
}  // namespace

void TickRow::create(lv_obj_t *parent, float x, float y, float width, float track_x, float track_width) {
    x_ = x;
    y_ = y;
    width_ = width;
    track_x_ = track_x;
    track_width_ = track_width;
    create_part(parent, {x, y - kLineHeight / 2, width, kLineHeight});
}

void TickRow::set(const Ticks &ticks) {
    std::array<Figure, TurnedValue::kMaxTicks> figures = {};
    for (size_t i = 0; i < ticks.size() && ticks[i].text != nullptr; i++) {
        std::snprintf(figures[i].text.data(), figures[i].text.size(), "%s", ticks[i].text);
        figures[i].at = ticks[i].at;
    }
    if (figures == figures_) return;
    figures_ = figures;
    redraw();
}

void TickRow::draw(Painter &painter) const {
    for (const Figure &figure : figures_) {
        const float room = text_width(figure.text.data(), kStyle.size) / 2;
        const float x = std::clamp(track_x_ + figure.at * track_width_, x_ + room, x_ + width_ - room);
        painter.text(figure.text.data(), x, y_, kStyle);
    }
}

}  // namespace ui
