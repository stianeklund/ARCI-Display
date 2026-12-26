#include "main_screen/gear_key.h"

#include "main_screen/layout.h"

namespace ui {
namespace {
constexpr Rect touch_area(float x) { return {x - 11, 0, 55, 54}; }
}  // namespace

void GearKey::create(lv_obj_t *parent, float x, SymbolSize size) {
    create_part(parent, touch_area(x));
    set_place(x, size);
}

void GearKey::set_place(float x, SymbolSize size) {
    if (x == x_) return;
    x_ = x;
    size_ = size;
    place(obj(), touch_area(x));
}

void GearKey::draw(Painter &painter) const {
    painter.symbol(Symbol::Gear, x_ + static_cast<float>(size_) / 2, main_layout::kFirstLineY, size_, color::kIdle);
}

}  // namespace ui
