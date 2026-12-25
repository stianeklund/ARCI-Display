#include "main_screen/filter_box.h"

#include <cstdio>

#include "main_screen/top_layout.h"
#include "theme/icons.h"

namespace ui {
namespace {
using main_layout::kFirstLineY;
using top_layout::kFilterWidth;
using top_layout::kFilterX;

constexpr Rect kTouch = {kFilterX - 8, 0, kFilterWidth + 16, 96};
constexpr TextSize kSize = TextSize::k20;
constexpr float kLineHeight = 24;

// Exact widths of FILTER A and FILTER B. Fonts round each letter, which would move the triangle visibly
constexpr float title_width(char name) { return name == 'B' ? 70.029f : 70.752f; }
}  // namespace

void FilterBox::create(lv_obj_t *parent) {
    create_part(parent, kTouch);
    width_.create(parent, kFilterX + kFilterWidth, kFirstLineY, kFilterWidth / 2, {.size = kSize, .align = Align::Right});
    graph_.create(parent, {kFilterX, 44, kFilterWidth, 34});
    set_name('A');
}

void FilterBox::set_name(char name) {
    std::snprintf(title_.data(), title_.size(), "FILTER %c", name);
    make_down_triangle(triangle_, kFilterX + title_width(name) + 7, kFirstLineY);
    redraw({kFilterX, kFirstLineY - kLineHeight / 2, kFilterWidth, kLineHeight});
}

void FilterBox::set(const Values &values) {
    if (values.name != title_[7]) set_name(values.name);
    width_.set(values.width_text);
    graph_.set(values.graph);
}

void FilterBox::draw(Painter &painter) const {
    painter.text(title_.data(), kFilterX, kFirstLineY, {.size = kSize, .color = color::kOn});
    painter.mask(triangle_, color::kOn);
}

}  // namespace ui
