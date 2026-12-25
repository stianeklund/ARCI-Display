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
constexpr float kBarBottom = kBottomRowY + 5;
constexpr float kNameY = kBottomRowY + 22, kNameTop = kNameY - 9, kNameBottom = kNameY + 10;
constexpr float kValueY = kBottomRowY + 52, kValueTop = kValueY - 18, kValueBottom = kValueY + 18;

constexpr bool opens_strip(BottomKey key) {
    return key == BottomKey::Mode || key == BottomKey::Band || key == BottomKey::Agc;
}

}  // namespace

void BottomField::create_key(lv_obj_t *parent, const char *name, int column, BottomKey key, Callback<BottomKey> on_press) {
    const float name_width = text_width(name, kNameSize);
    x_ = column_x(column);
    width_ = kColumnPitch;
    longest_value_ = kWidth;  // The values of keys are short and are not cut
    name_ = name;
    name_x_ = x_ + (width_ - name_width - (opens_strip(key) ? 17 : 0)) / 2;
    if (opens_strip(key)) make_down_triangle(triangle_, name_x_ + name_width + 6, kNameY);
    create_touch(parent, key, on_press);
    // "+36.1M" is wider than the touch area on the small screen
    lv_obj_add_event_cb(
        obj(), [](lv_event_t *event) { lv_event_set_ext_draw_size(event, px(3)); }, LV_EVENT_REFR_EXT_DRAW_SIZE, nullptr);
    lv_obj_refresh_ext_draw_size(obj());
}

void BottomField::create_touch(lv_obj_t *parent, BottomKey key, Callback<BottomKey> on_press) {
    key_ = key;
    on_press_ = on_press;
    create_part(parent, {x_ + 1, kBottomTouchY, width_ - 2, kKeyNamesY - kBottomTouchY});
    set_action(Trigger::Press, {[](void *context) {
                                    const auto &field = *static_cast<BottomField *>(context);
                                    field.on_press_(field.key_);
                                },
                                this});
    lv_obj_set_clickable(obj(), false);
}

void BottomField::create_wide(lv_obj_t *parent, const char *name, int column, BottomKey key,
                              Callback<BottomKey> on_press) {
    x_ = column_x(column);
    width_ = 2 * kColumnPitch;
    longest_value_ = width_ - 4;
    name_ = name;
    name_x_ = x_ + (width_ - text_width(name, kNameSize)) / 2;
    create_touch(parent, key, on_press);
}

void BottomField::show(const char *value, const Look &look) {
    char shown[sizeof value_] = "";
    fit_text(value, longest_value_, kValueSize, shown, sizeof shown);

    // Only the changed lines are redrawn, and a value alone only as wide as it is or was
    const float value_width = text_width(shown, kValueSize);
    float top = kValueBottom, bottom = kBottomRowY, width = 0;
    const auto changed = [&](float from, float to, float wide) {
        top = std::min(top, from);
        bottom = std::max(bottom, to);
        width = std::max(width, wide);
    };
    if (look.bar != look_.bar) changed(kBottomRowY, kBarBottom, width_);
    if (!lv_color_eq(look.name_color, look_.name_color) || look.triangle != look_.triangle) {
        changed(kNameTop, kNameBottom, width_);
    }
    if (std::strcmp(shown, value_) != 0 || !lv_color_eq(look.value_color, look_.value_color)) {
        changed(kValueTop, kValueBottom, std::max(value_width, value_width_) + 2);
    }

    lv_obj_set_clickable(obj(), look.touch);
    std::memcpy(value_, shown, sizeof value_);
    value_width_ = value_width;
    look_ = look;
    if (top < bottom) redraw({x_ + (width_ - width) / 2, top, width, bottom - top});
}

void BottomField::draw(Painter &painter) const {
    if (look_.bar != Bar::None) {
        painter.rect({x_ + kBarGap / 2, kBottomRowY, kBarWidth, kBarBottom - kBottomRowY},
                     look_.bar == Bar::Lit ? color::kOn : color::kUnlit);
    }
    painter.text(name_, name_x_, kNameY, {.size = kNameSize, .color = look_.name_color});
    if (look_.triangle) painter.mask(triangle_, look_.name_color);
    painter.text(value_, x_ + (width_ - value_width_) / 2, kValueY, {.size = kValueSize, .color = look_.value_color});
}

}  // namespace ui
