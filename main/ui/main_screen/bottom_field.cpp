#include "main_screen/bottom_field.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "main_screen/layout.h"
#include "theme/icons.h"
#include "theme/typography.h"

namespace ui {
namespace {

using namespace main_layout;

constexpr TextSize kNameSize = TextSize::k20;
constexpr TextSize kValueSizes[] = {TextSize::k28, TextSize::k26, TextSize::k24, TextSize::k22};
constexpr float kBarHeight = 5;
constexpr int kAntennaColumns = 2;  // Its names are long
constexpr int kModeColumns = 2;     // "USB-D" is wider than one

constexpr bool opens_strip(BottomKey key) {
    return key == BottomKey::Mode || key == BottomKey::Band || key == BottomKey::Agc || key == BottomKey::Antenna;
}

constexpr int columns_of(BottomKey key) {
    return key == BottomKey::Mode ? kModeColumns : key == BottomKey::Antenna ? kAntennaColumns : 1;
}

}  // namespace

void BottomField::create(lv_obj_t *parent, const Lines &lines, const char *name, int column, int columns,
                         bool triangle, float shift) {
    lines_ = &lines;
    const float name_width = text_width(name, kNameSize, Weight::Wide);
    x_ = column_x(column);
    width_ = columns * kColumnPitch;
    centre_ = x_ + width_ / 2 + shift;
    // The values of one column are short and are not cut. The antenna keeps away from its neighbours
    longest_value_ = columns > 1 ? width_ - 2 * shift - 8 : kWidth;
    name_ = name;
    name_x_ = centre_ - (name_width + (triangle ? kTriangleGap + kDownTriangleWidth : 0)) / 2;
    if (triangle) make_down_triangle(triangle_, name_x_ + name_width + kTriangleGap, name_y());
    create_part(parent, {x_ + 1, lines.top - kBottomTouchAbove, width_ - 2, lines.end - lines.top + kBottomTouchAbove});
    if (columns > 1) return;
    // "160 m" beside its column is wider than the touch area on the small screen
    lv_obj_add_event_cb(
        obj(), [](lv_event_t *event) { lv_event_set_ext_draw_size(event, px(5)); }, LV_EVENT_REFR_EXT_DRAW_SIZE, nullptr);
    lv_obj_refresh_ext_draw_size(obj());
}

void BottomField::create_text(lv_obj_t *parent, const Lines &lines, const char *name, int column,
                              float shift) {
    create(parent, lines, name, column, kAntennaColumns, false, shift);
}

void BottomField::create_key(lv_obj_t *parent, const Lines &lines, const char *name, int column, BottomKey key,
                             Callback<BottomKey> on_press, float shift) {
    create(parent, lines, name, column, columns_of(key), opens_strip(key), shift);
    key_ = key;
    on_press_ = on_press;
    set_action(Trigger::Press, {[](void *context) {
                                    const auto &field = *static_cast<BottomField *>(context);
                                    field.on_press_(field.key_);
                                },
                                this});
    lv_obj_set_clickable(obj(), false);
}

void BottomField::show(const char *value, const BottomLook &look, const Suffix &suffix) {
    char shown[sizeof value_] = "";
    std::snprintf(shown, sizeof shown, "%s%s", value, suffix.text);
    const float room = std::min(longest_value_, width_ - 6);
    const TextSize size = fitting_size(shown, room, kValueSizes, std::size(kValueSizes), Weight::Wide);
    const float suffix_width = text_width(suffix.text, size, Weight::Wide);
    fit_text(value, longest_value_ - suffix_width, size, shown, sizeof shown, Weight::Wide);

    // Only the changed lines are redrawn, and a value alone only as wide as it is or was
    const float head_width = text_width(shown, size, Weight::Wide), value_width = head_width + suffix_width;
    float top = lines_->end, bottom = lines_->top, left = centre_, right = centre_;
    const auto changed = [&](float from, float to, float x, float width) {
        top = std::min(top, from);
        bottom = std::max(bottom, to);
        left = std::min(left, x);
        right = std::max(right, x + width);
    };
    if (look.bar != look_.bar) changed(lines_->top, lines_->top + kBarHeight, x_, width_);
    if (!lv_color_eq(look.name_color, look_.name_color) || look.triangle != look_.triangle) {
        changed(name_y() - 9, name_y() + 10, x_, width_);
    }
    if (std::strcmp(shown, value_) != 0 || !lv_color_eq(look.value_color, look_.value_color) ||
        std::strcmp(suffix.text, suffix_.text) != 0 || !lv_color_eq(suffix.color, suffix_.color)) {
        const float width = std::max(value_width, value_width_) + 2;
        changed(value_y() - 18, value_y() + 18, centre_ - width / 2, width);
    }

    lv_obj_set_clickable(obj(), look.touch);
    std::memcpy(value_, shown, sizeof value_);
    head_width_ = head_width;
    value_width_ = value_width;
    suffix_ = suffix;
    value_size_ = size;
    look_ = look;
    if (top < bottom) redraw({left, top, right - left, bottom - top});
}

void BottomField::draw(Painter &painter) const {
    if (look_.bar != BottomLook::Bar::None) {
        painter.rect({x_ + kBarGap / 2, lines_->top, kBarWidth, kBarHeight},
                     look_.bar == BottomLook::Bar::Lit ? color::kOn : color::kUnlit);
    }
    painter.text(name_, name_x_, name_y(), {.size = kNameSize, .color = look_.name_color, .weight = Weight::Wide});
    if (look_.triangle) painter.mask(triangle_, look_.name_color);
    const float x = centre_ - value_width_ / 2;
    painter.text(value_, x, value_y(), {.size = value_size_, .color = look_.value_color, .weight = Weight::Wide});
    painter.text(suffix_.text, x + head_width_, value_y(), {.size = value_size_, .color = suffix_.color, .weight = Weight::Wide});
}

}  // namespace ui
