#include "main_screen/function_word.h"

#include <cstring>

#include "main_screen/layout.h"
#include "theme/icons.h"

namespace ui {
namespace {

using namespace main_layout;

constexpr float kTextY = kTopPanelHeight - 21;
constexpr float kTextTop = kTopPanelHeight - 30;
constexpr float kBarHeight = 5;
constexpr float kBarY = kTopPanelHeight - kBarHeight;
constexpr float kTriangleSpace = 17;

constexpr bool opens_strip(FunctionKey key) {
    return key == FunctionKey::Tuner || key == FunctionKey::Notch || key == FunctionKey::NoiseReduction ||
           key == FunctionKey::NoiseBlanker;
}

lv_color_t text_color(LampState state) {
    switch (state) {
        case LampState::On: return color::kOn;
        case LampState::OnWithoutEffect: return color::kIdle;
        case LampState::Busy: return color::kTransmit;
        case LampState::Off:
        case LampState::Blocked: break;
    }
    return color::kOff;
}

lv_color_t bar_color(LampState state) {
    if (state == LampState::Busy) return color::kTransmit;
    return state == LampState::Off ? color::kUnlit : color::kOn;
}

}  // namespace

void FunctionWord::create(lv_obj_t *parent, FunctionKey key, Callback<FunctionKey> on_press) {
    key_ = key;
    on_press_ = on_press;
    create_part(parent, {column_x(static_cast<int>(key)) - 1, kWordsTouchY, kColumnPitch + 2, kWordsTouchHeight});
    set_action(Trigger::Press, {[](void *context) {
                                    const auto &word = *static_cast<FunctionWord *>(context);
                                    word.on_press_(word.key_);
                                },
                                this});
    lv_obj_set_clickable(obj(), false);
}

void FunctionWord::show(const char *text, LampState state, bool touch) {
    char shown[sizeof text_] = "";
    fit_text(text, kWidth, TextSize::k20, shown, sizeof shown);  // Only copied: no word is that wide
    const bool blocked = state == LampState::Blocked, strip = opens_strip(key_);
    lv_obj_set_clickable(obj(), touch && (strip || !blocked));
    const bool wants_triangle = touch && strip && !blocked;
    const bool new_shape = std::strcmp(shown, text_) != 0 || wants_triangle != wants_triangle_;
    if (!new_shape && state == state_) return;

    const bool new_text = new_shape || !lv_color_eq(text_color(state), text_color(state_));
    std::memcpy(text_, shown, sizeof text_);
    state_ = state;
    wants_triangle_ = wants_triangle;
    if (new_shape) lay_out();
    const float top = new_text ? kTextTop : kBarY;
    redraw({column_x(static_cast<int>(key_)), top, kColumnPitch, kTopPanelHeight - top});
}

void FunctionWord::lay_out() {
    const float centre = column_x(static_cast<int>(key_)) + kColumnPitch / 2;
    has_triangle_ = false;
    size_ = text_width(text_, TextSize::k20) <= kBarWidth ? TextSize::k20 : TextSize::k18;
    if (wants_triangle_) {
        for (const TextSize size : {TextSize::k20, TextSize::k18, TextSize::k16}) {
            if (text_width(text_, size) + kTriangleSpace > kColumnPitch - 4) continue;
            size_ = size;
            has_triangle_ = true;
            break;
        }
    }
    const float width = text_width(text_, size_);
    text_x_ = centre - width / 2 - (has_triangle_ ? 8 : 0);
    if (has_triangle_) make_down_triangle(triangle_, centre + width / 2 - 2, kTextY);
}

void FunctionWord::draw(Painter &painter) const {
    const lv_color_t color = text_color(state_);
    painter.text(text_, text_x_, kTextY, {.size = size_, .color = color});
    if (has_triangle_) painter.mask(triangle_, color);
    if (state_ == LampState::Blocked) return;
    painter.rect({column_x(static_cast<int>(key_)) + kBarGap / 2, kBarY, kBarWidth, kBarHeight}, bar_color(state_));
}

}  // namespace ui
