#include "main_screen/line_field.h"

#include <algorithm>
#include <cstdio>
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

void LineField::create(lv_obj_t *parent, const char *name, const Place &place, BottomKey key, Callback<BottomKey> on_press) {
    name_ = name;
    place_ = place;
    name_room_ = name[0] == 0 ? 0 : text_width(name, kNameSize, Weight::Wide) + kAfterName;
    value_x_ = place.x + name_room_;
    key_ = key;
    on_press_ = on_press;
    create_part(parent, {place.x - kLineTouchBefore, place.top - kLineTouchBefore, place.width, kLineTouchHeight});
    set_action(Trigger::Press, {[](void *context) {
                                    const auto &field = *static_cast<LineField *>(context);
                                    field.on_press_(field.key_);
                                },
                                this});
    lv_obj_set_clickable(obj(), false);
}

void LineField::show(const char *value, const BottomLook &look, const Suffix &suffix) {
    const float room = place_.width - kTriangleRoom;
    const float suffix_width = text_width(suffix.text, kValueSize, Weight::Wide);
    const bool named = !place_.name_gives_way || text_width(value, kValueSize, Weight::Wide) + suffix_width <= room - name_room_;
    const float value_x = named ? place_.x + name_room_ : place_.x;
    char shown[sizeof value_] = "";
    fit_text(value, place_.x + room - value_x - suffix_width, kValueSize, shown, sizeof shown, Weight::Wide);
    const float head_width = text_width(shown, kValueSize, Weight::Wide), width = head_width + suffix_width;
    const bool new_name = !lv_color_eq(look.name_color, look_.name_color) || value_x != value_x_;
    const bool changed = new_name || std::strcmp(shown, value_) != 0 || !lv_color_eq(look.value_color, look_.value_color) ||
                         std::strcmp(suffix.text, suffix_.text) != 0 || !lv_color_eq(suffix.color, suffix_.color) ||
                         look.triangle != look_.triangle;
    lv_obj_set_clickable(obj(), look.touch);
    look_ = look;
    if (!changed) return;
    const float from = new_name ? place_.x : value_x;
    const float to = std::max(value_x + width, value_x_ + value_width_) + kBeforeTriangle + 13;
    value_x_ = value_x;
    std::memcpy(value_, shown, sizeof value_);
    head_width_ = head_width;
    value_width_ = width;
    suffix_ = suffix;
    const float y = place_.top + kLineHeight / 2;
    make_down_triangle(triangle_, value_x_ + width + kBeforeTriangle, y);
    redraw({from - 1, y - 17, to - from + 2, 32});  // With the ring of an Å
}

void LineField::draw(Painter &painter) const {
    const float y = place_.top + kLineHeight / 2;
    if (value_x_ > place_.x) painter.text(name_, place_.x, y, {.size = kNameSize, .color = look_.name_color, .weight = Weight::Wide});
    painter.text(value_, value_x_, y, {.size = kValueSize, .color = look_.value_color, .weight = Weight::Wide});
    painter.text(suffix_.text, value_x_ + head_width_, y, {.size = kValueSize, .color = suffix_.color, .weight = Weight::Wide});
    if (look_.triangle) painter.mask(triangle_, look_.name_color);
}

}  // namespace ui
