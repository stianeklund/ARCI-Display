#include "main_screen/line_field.h"

#include <algorithm>
#include <cstring>

#include "main_screen/layout.h"
#include "theme/icons.h"

namespace ui {
namespace {

using namespace main_layout;

constexpr TextSize kNameSize = TextSize::k18, kValueSize = TextSize::k24;
constexpr float kAfterName = 8;
constexpr float kBeforeTriangle = 7;
// The touch area ends earlier than the width of the field by as much as it starts before it, and what is outside is not drawn
constexpr float kTriangleRoom = kBeforeTriangle + kDownTriangleWidth + kLineTouchBefore + 2;

}  // namespace

void LineField::create(lv_obj_t *parent, const char *name, float x, float width, BottomKey key, Callback<BottomKey> on_press) {
    name_ = name;
    x_ = x;
    value_x_ = name[0] == 0 ? x : x + text_width(name, kNameSize, Weight::Wide) + kAfterName;
    longest_value_ = x + width - value_x_ - kTriangleRoom;
    key_ = key;
    on_press_ = on_press;
    create_part(parent, {x - kLineTouchBefore, kBottomRowY - kLineTouchBefore, width, kLineTouchHeight});
    set_action(Trigger::Press, {[](void *context) {
                                    const auto &field = *static_cast<LineField *>(context);
                                    field.on_press_(field.key_);
                                },
                                this});
    lv_obj_set_clickable(obj(), false);
}

void LineField::show(const char *value, const BottomLook &look) {
    char shown[sizeof value_] = "";
    fit_text(value, longest_value_, kValueSize, shown, sizeof shown, Weight::Wide);
    const float width = text_width(shown, kValueSize, Weight::Wide);
    const bool new_name = !lv_color_eq(look.name_color, look_.name_color);
    const bool changed = new_name || std::strcmp(shown, value_) != 0 || !lv_color_eq(look.value_color, look_.value_color) ||
                         look.triangle != look_.triangle;
    lv_obj_set_clickable(obj(), look.touch);
    look_ = look;
    if (!changed) return;
    const float from = new_name ? x_ : value_x_, to = value_x_ + std::max(width, value_width_) + kBeforeTriangle + 13;
    std::memcpy(value_, shown, sizeof value_);
    value_width_ = width;
    make_down_triangle(triangle_, value_x_ + width + kBeforeTriangle, kBottomLineY);
    redraw({from - 1, kBottomLineY - 17, to - from + 2, 32});  // With the ring of an Å
}

void LineField::draw(Painter &painter) const {
    painter.text(name_, x_, kBottomLineY, {.size = kNameSize, .color = look_.name_color, .weight = Weight::Wide});
    painter.text(value_, value_x_, kBottomLineY, {.size = kValueSize, .color = look_.value_color, .weight = Weight::Wide});
    if (look_.triangle) painter.mask(triangle_, look_.name_color);
}

}  // namespace ui
