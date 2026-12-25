#include "main_screen/gear_key.h"

#include "main_screen/layout.h"
#include "theme/icons.h"

namespace ui {
namespace {
constexpr Rect kTouch = {kWidth - 55, 0, 55, 54};
constexpr float kSize = 22;
}  // namespace

void GearKey::create(lv_obj_t *parent) {
    create_part(parent, kTouch);
    make_icon(gear_, Icon::Gear, kWidth - main_layout::kMargin - kSize, main_layout::kFirstLineY - kSize / 2, kSize);
}

void GearKey::draw(Painter &painter) const { painter.mask(gear_, color::kIdle); }

}  // namespace ui
