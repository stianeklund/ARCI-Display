#include "main_screen/macros_key.h"

#include "main_screen/layout.h"
#include "theme/icons.h"

namespace ui {
namespace {
using main_layout::kFirstLineY;

constexpr char kWord[] = "F-KEYS";
constexpr TextSize kSize = TextSize::k18;
constexpr float kTriangleGap = 6, kTriangleWidth = 11;
constexpr float kTouchMargin = 8, kTouchHeight = 54;
}  // namespace

void MacrosKey::create(lv_obj_t *parent, float right_x) {
    const float width = text_width(kWord, kSize) + kTriangleGap + kTriangleWidth;
    x_ = right_x - width;
    create_part(parent, {x_ - kTouchMargin, 0, width + 14, kTouchHeight});
    make_down_triangle(triangle_, right_x - kTriangleWidth, kFirstLineY);
}

void MacrosKey::show(bool opens, bool touch) {
    lv_obj_set_clickable(obj(), touch);
    if (opens == opens_) return;
    opens_ = opens;
    redraw();
}

void MacrosKey::draw(Painter &painter) const {
    painter.text(kWord, x_, kFirstLineY, {.size = kSize, .color = color::kIdle});
    if (opens_) painter.mask(triangle_, color::kIdle);
}

}  // namespace ui
