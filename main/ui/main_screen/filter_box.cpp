#include "main_screen/filter_box.h"

#include <cstdio>

#include "main_screen/top_layout.h"
#include "theme/icons.h"

namespace ui {
namespace {
constexpr float kTouchMargin = 8, kTouchHeight = top_layout::kRuleY - 2;
constexpr TextSize kSize = TextSize::k20;
constexpr float kLineHeight = 24;
constexpr float kTriangleGap = 7;
}  // namespace

void FilterBox::create(lv_obj_t *parent, const Place &place) {
    x_ = place.x;
    width_ = place.width;
    line_y_ = place.line_y;
    create_part(parent, {x_ - kTouchMargin, 0, width_ + 2 * kTouchMargin, kTouchHeight});
    width_text_.create(parent, x_ + width_, line_y_, width_ / 2, {.size = kSize, .align = Align::Right});
    if (place.shape_height > 0) graph_.create(parent, {x_, place.shape_y, width_, place.shape_height});
    set_name('A', false);
}

void FilterBox::set_name(char name, bool listening) {
    name_ = name;
    listening_ = listening;
    std::snprintf(title_.data(), title_.size(), "%s %c", listening ? "LISTEN" : "FILTER", name);
    make_down_triangle(triangle_, x_ + text_width(title_.data(), kSize, Weight::Wide) + kTriangleGap, line_y_);
    redraw({x_, line_y_ - kLineHeight / 2, width_, kLineHeight});
}

void FilterBox::set(const Values &values) {
    if (values.name != name_ || values.listening != listening_) set_name(values.name, values.listening);
    width_text_.set(values.width_text);
    if (graph_.obj() != nullptr) graph_.set(values.graph);
}

void FilterBox::show(bool shown) {
    lv_obj_set_hidden(obj(), !shown);
    lv_obj_set_hidden(width_text_.obj(), !shown);
    if (graph_.obj() != nullptr) lv_obj_set_hidden(graph_.obj(), !shown);
}

void FilterBox::draw(Painter &painter) const {
    painter.text(title_.data(), x_, line_y_, {.size = kSize, .color = color::kOn, .weight = Weight::Wide});
    painter.mask(triangle_, color::kOn);
}

}  // namespace ui
