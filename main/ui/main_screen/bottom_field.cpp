#include "main_screen/bottom_field.h"

#include <algorithm>
#include <cstring>

#include "main_screen/layout.h"
#include "theme/icons.h"
#include "theme/typography.h"

namespace ui {
namespace {

using namespace main_layout;

constexpr TextSize kNameSize = TextSize::k20, kValueSize = TextSize::k28;
constexpr float kBarHeight = 5;

constexpr bool opens_strip(BottomKey key) {
    return key == BottomKey::Mode || key == BottomKey::Band || key == BottomKey::Agc || key == BottomKey::Antenna;
}

}  // namespace

void BottomField::create(lv_obj_t *parent, const Lines &lines, const char *name, int column, int columns,
                         bool triangle) {
    lines_ = &lines;
    const float name_width = text_width(name, kNameSize);
    x_ = column_x(column);
    width_ = columns * kColumnPitch;
    longest_value_ = columns > 1 ? width_ - 4 : kWidth;  // The values of one column are short and are not cut
    name_ = name;
    name_x_ = x_ + (width_ - name_width - (triangle ? 17 : 0)) / 2;
    if (triangle) make_down_triangle(triangle_, name_x_ + name_width + 6, name_y());
    create_part(parent, {x_ + 1, lines.top - kBottomTouchAbove, width_ - 2, lines.end - lines.top + kBottomTouchAbove});
    if (columns > 1) return;
    // "+36.1M" is wider than the touch area on the small screen
    lv_obj_add_event_cb(
        obj(), [](lv_event_t *event) { lv_event_set_ext_draw_size(event, px(3)); }, LV_EVENT_REFR_EXT_DRAW_SIZE, nullptr);
    lv_obj_refresh_ext_draw_size(obj());
}

void BottomField::create_text(lv_obj_t *parent, const Lines &lines, const char *name, int column) {
    create(parent, lines, name, column, 2, false);
}

void BottomField::create_key(lv_obj_t *parent, const Lines &lines, const char *name, int column, BottomKey key,
                             Callback<BottomKey> on_press) {
    create(parent, lines, name, column, key == BottomKey::Antenna ? 2 : 1, opens_strip(key));
    key_ = key;
    on_press_ = on_press;
    set_action(Trigger::Press, {[](void *context) {
                                    const auto &field = *static_cast<BottomField *>(context);
                                    field.on_press_(field.key_);
                                },
                                this});
    lv_obj_set_clickable(obj(), false);
}

void BottomField::show(const char *value, const BottomLook &look) {
    char shown[sizeof value_] = "";
    fit_text(value, longest_value_, kValueSize, shown, sizeof shown);

    // Only the changed lines are redrawn, and a value alone only as wide as it is or was
    const float value_width = text_width(shown, kValueSize);
    float top = lines_->end, bottom = lines_->top, width = 0;
    const auto changed = [&](float from, float to, float wide) {
        top = std::min(top, from);
        bottom = std::max(bottom, to);
        width = std::max(width, wide);
    };
    if (look.bar != look_.bar) changed(lines_->top, lines_->top + kBarHeight, width_);
    if (!lv_color_eq(look.name_color, look_.name_color) || look.triangle != look_.triangle) {
        changed(name_y() - 9, name_y() + 10, width_);
    }
    if (std::strcmp(shown, value_) != 0 || !lv_color_eq(look.value_color, look_.value_color)) {
        changed(value_y() - 18, value_y() + 18, std::max(value_width, value_width_) + 2);
    }

    lv_obj_set_clickable(obj(), look.touch);
    std::memcpy(value_, shown, sizeof value_);
    value_width_ = value_width;
    look_ = look;
    if (top < bottom) redraw({x_ + (width_ - width) / 2, top, width, bottom - top});
}

void BottomField::draw(Painter &painter) const {
    if (look_.bar != BottomLook::Bar::None) {
        painter.rect({x_ + kBarGap / 2, lines_->top, kBarWidth, kBarHeight},
                     look_.bar == BottomLook::Bar::Lit ? color::kOn : color::kUnlit);
    }
    painter.text(name_, name_x_, name_y(), {.size = kNameSize, .color = look_.name_color});
    if (look_.triangle) painter.mask(triangle_, look_.name_color);
    painter.text(value_, x_ + (width_ - value_width_) / 2, value_y(), {.size = kValueSize, .color = look_.value_color});
}

}  // namespace ui
