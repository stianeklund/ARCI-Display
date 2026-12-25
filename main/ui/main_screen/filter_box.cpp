#include "main_screen/filter_box.h"

#include <cstdio>

#include "main_screen/top_layout.h"
#include "theme/icons.h"

namespace ui {
namespace {
using main_layout::kFirstLineY;

constexpr float kTouchMargin = 8, kTouchHeight = top_layout::kRuleY - 2;
constexpr TextSize kSize = TextSize::k20;
constexpr float kLineHeight = 24;

// Exact widths of FILTER A and FILTER B. Fonts round each letter, which would move the triangle visibly
constexpr float title_width(char name) { return name == 'B' ? 70.029f : 70.752f; }
}  // namespace

void FilterBox::create(lv_obj_t *parent, const Place &place) {
    x_ = place.x;
    width_ = place.width;
    create_part(parent, {x_ - kTouchMargin, 0, width_ + 2 * kTouchMargin, kTouchHeight});
    width_text_.create(parent, x_ + width_, kFirstLineY, width_ / 2, {.size = kSize, .align = Align::Right});
    graph_.create(parent, {x_, place.shape_y, width_, place.shape_height});
    set_name('A');
}

void FilterBox::set_name(char name) {
    std::snprintf(title_.data(), title_.size(), "FILTER %c", name);
    make_down_triangle(triangle_, x_ + title_width(name) + 7, kFirstLineY);
    redraw({x_, kFirstLineY - kLineHeight / 2, width_, kLineHeight});
}

void FilterBox::set(const Values &values) {
    if (values.name != title_[7]) set_name(values.name);
    width_text_.set(values.width_text);
    graph_.set(values.graph);
}

void FilterBox::draw(Painter &painter) const {
    painter.text(title_.data(), x_, kFirstLineY, {.size = kSize, .color = color::kOn});
    painter.mask(triangle_, color::kOn);
}

}  // namespace ui
