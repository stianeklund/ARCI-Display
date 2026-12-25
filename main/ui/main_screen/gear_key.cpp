#include "main_screen/gear_key.h"

#include <algorithm>

#include "main_screen/layout.h"
#include "theme/icons.h"

namespace ui {
namespace {
constexpr float kSize = 22;

constexpr Rect touch_area(float x) { return {std::min(kWidth - 55, x - 17), 0, 55, 54}; }
}  // namespace

void GearKey::create(lv_obj_t *parent, float x) {
    create_part(parent, touch_area(x));
    move_to(x);
}

void GearKey::move_to(float x) {
    if (x == x_) return;
    x_ = x;
    make_icon(gear_, Icon::Gear, x, main_layout::kFirstLineY - kSize / 2, kSize);
    place(obj(), touch_area(x));
}

void GearKey::draw(Painter &painter) const { painter.mask(gear_, color::kIdle); }

}  // namespace ui
