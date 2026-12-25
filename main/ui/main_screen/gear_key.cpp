#include "main_screen/gear_key.h"

#include "main_screen/layout.h"
#include "theme/icons.h"

namespace ui {
namespace {
constexpr Rect touch_area(float x) { return {x - 11, 0, 55, 54}; }
}  // namespace

void GearKey::create(lv_obj_t *parent, float x, float size) {
    create_part(parent, touch_area(x));
    set_place(x, size);
}

void GearKey::set_place(float x, float size) {
    if (x == x_) return;
    x_ = x;
    make_icon(gear_, Icon::Gear, x, main_layout::kFirstLineY - size / 2, size);
    place(obj(), touch_area(x));
}

void GearKey::draw(Painter &painter) const { painter.mask(gear_, color::kIdle); }

}  // namespace ui
