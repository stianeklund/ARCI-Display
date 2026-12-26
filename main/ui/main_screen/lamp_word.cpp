#include "main_screen/lamp_word.h"

namespace ui {

constexpr float kBarHeight = 5;

void LampWord::create(lv_obj_t *parent, const char *word, const Place &place, BottomKey key, Weight weight,
                      Callback<BottomKey> on_press) {
    word_ = word;
    weight_ = weight;
    width_ = text_width(word, kSize, weight) - 0.05f;  // An exact half pixel is rounded down, as in the mockup
    place_ = place;
    key_ = key;
    on_press_ = on_press;
    create_part(parent, place.touch);
    set_action(Trigger::Press, {[](void *context) {
                                    const auto &lamp = *static_cast<LampWord *>(context);
                                    lamp.on_press_(lamp.key_);
                                },
                                this});
    lv_obj_set_clickable(obj(), false);
}

void LampWord::show(const BottomLook &look) {
    lv_obj_set_clickable(obj(), look.touch);
    const bool same = lv_color_eq(look.name_color, look_.name_color) && look.bar == look_.bar;
    look_ = look;
    if (same) return;
    redraw({place_.x - 1, place_.y - 9, width_ + 2, 19});
    redraw({place_.x, place_.bar_y, width_, kBarHeight});
}

void LampWord::move_to(float x) {
    if (x == place_.x) return;
    place_.touch.x += x - place_.x;
    place_.x = x;
    place(obj(), place_.touch);
}

void LampWord::draw(Painter &painter) const {
    painter.text(word_, place_.x, place_.y, {.size = kSize, .color = look_.name_color, .weight = weight_});
    if (look_.bar == BottomLook::Bar::None) return;
    painter.rect({place_.x, place_.bar_y, width_, kBarHeight}, look_.bar == BottomLook::Bar::Lit ? color::kOn : color::kUnlit);
}

}  // namespace ui
