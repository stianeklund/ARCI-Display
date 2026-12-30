#include "widgets/key.h"

#include <algorithm>
#include <cstring>

#include "theme/icons.h"
#include "widgets/knob_mark.h"

namespace ui {
namespace {

constexpr uint32_t kFirstRepeatMs = 450, kRepeatMs = 90;
constexpr float kTwoLineHeight = 50;  // The lowest key with room for two lines
constexpr float kLinePitch = 20;

struct Colors {
    lv_color_t face, ink;
};

constexpr Colors colors(KeyLook look) {
    switch (look) {
        case KeyLook::Plain: return {color::kKey, color::kValue};
        case KeyLook::Selected: return {color::kOn, color::kOnInk};
        case KeyLook::SelectedOff: return {color::kIdle, color::kBackground};
        case KeyLook::Danger: return {color::kKey, color::kTransmit};
        case KeyLook::Alarm: return {color::kTransmit, color::kValue};
        case KeyLook::Waiting: return {color::kKey, color::kIdle};
        case KeyLook::Refused: return {color::kPanel, color::kIdle};
        case KeyLook::Dim: return {color::kPanel, color::kOff};
    }
    return {color::kKey, color::kValue};
}

// The last space that leaves a first line that fits, or the first space. Null without a space
const char *line_break(const char *text, float room, char *line, size_t line_size) {
    const char *at = std::strchr(text, ' ');
    for (const char *space = at; space != nullptr; space = std::strchr(space + 1, ' ')) {
        const size_t length = space - text;
        if (length >= line_size) break;
        std::memcpy(line, text, length);
        line[length] = 0;
        if (space != at && text_width(line, TextSize::k16, Weight::Wide) > room) break;
        at = space;
    }
    return at;
}

}  // namespace

Key::~Key() { stop_repeating(); }

void Key::create(lv_obj_t *parent, const Rect &key, const Rect &touch) {
    key_ = key;
    create_part(parent, touch);
}

void Key::set_text(const char *text, TextSize largest) {
    const float room = key_.w - kTextMargin;
    const TextSize sizes[] = {largest, std::min(largest, TextSize::k18), TextSize::k16};
    Label label;
    label.size = fitting_size(text, room, sizes, std::size(sizes), Weight::Wide);
    const char *split = nullptr;
    if (key_.h >= kTwoLineHeight && text_width(text, label.size, Weight::Wide) > room) {
        split = line_break(text, room, label.text, sizeof label.text);
    }
    if (split != nullptr) {
        char first[sizeof label.text - 8];  // Leaves room for some of the second line
        const size_t length = std::min<size_t>(split - text, sizeof first - 1);
        std::memcpy(first, text, length);
        first[length] = 0;
        label.text[0] = 0;
        fit_text(first, room, label.size, label.text, sizeof first, Weight::Wide);
        label.second = std::strlen(label.text) + 1;
        fit_text(split + 1, room, label.size, label.text + label.second, sizeof label.text - label.second, Weight::Wide);
    } else {
        fit_text(text, room, label.size, label.text, sizeof label.text, Weight::Wide);
    }
    // What is left behind the text of the attempts above must not count as a difference
    const size_t used = label.second + std::strlen(label.text + label.second);
    std::memset(label.text + used, 0, sizeof label.text - used);
    if (content_ == Content::Text && label == label_) return;
    content_ = Content::Text;
    label_ = label;
    redraw(key_);
}

void Key::set_sign(KeySign sign) {
    const float x = key_.x + key_.w / 2, y = key_.y + key_.h / 2;
    if (sign == KeySign::Minus || sign == KeySign::Plus) {
        content_ = sign == KeySign::Minus ? Content::Minus : Content::Plus;
    } else {
        content_ = Content::Arrow;
        if (arrow_ == nullptr) arrow_ = std::make_unique<ShapeMask>();
        const bool left = sign == KeySign::Left;
        make_arrow(*arrow_, left ? x - 1 : x + 1, y, left ? Side::Left : Side::Right);
    }
    redraw(key_);
}

void Key::set_marked(bool marked) {
    if (marked == marked_) return;
    marked_ = marked;
    redraw(key_);
}

void Key::set_look(KeyLook look, bool touchable) {
    if (touchable != touchable_) {
        touchable_ = touchable;
        lv_obj_set_clickable(obj(), touchable);
    }
    if (look == look_) return;
    look_ = look;
    redraw(key_);
}

void Key::set_action(Trigger trigger, Action action) {
    Part::set_action(trigger, action);
    lv_obj_set_clickable(obj(), touchable_);
}

void Key::set_repeating_action(Action action) {
    repeated_ = action;
    set_action(Trigger::Press, {on_hold_start, this});
}

void Key::on_hold_start(void *context) {
    Key &key = *static_cast<Key *>(context);
    if (key.hold_timer_ == nullptr) key.hold_timer_ = lv_timer_create(on_hold_timer, kFirstRepeatMs, &key);
    lv_timer_set_period(key.hold_timer_, kFirstRepeatMs);
    lv_timer_reset(key.hold_timer_);
    key.repeated_();  // Last: it may delete the key
}

void Key::on_hold_timer(lv_timer_t *timer) {
    Key &key = *static_cast<Key *>(lv_timer_get_user_data(timer));
    // LVGL keeps a key pressed when it, its container or its screen disappears under the finger
    if (key.obj() == nullptr || !key.touchable_ || !lv_obj_has_state(key.obj(), LV_STATE_PRESSED) ||
        !lv_obj_is_visible(key.obj())) {
        key.stop_repeating();
        return;
    }
    lv_timer_set_period(timer, kRepeatMs);
    key.repeated_();
}

void Key::stop_repeating() {
    if (hold_timer_ != nullptr) lv_timer_delete(hold_timer_);
    hold_timer_ = nullptr;
}

void Key::draw(Painter &painter) const {
    if (!painter.visible(to_px(key_))) return;
    const Colors now = colors(look_);
    const float x = key_.x + key_.w / 2, y = key_.y + key_.h / 2;
    painter.rect(key_, now.face);
    if (marked_) painter.rect({key_.x, key_.y, kKnobMarkWidth, key_.h}, color::kOn);
    if (content_ == Content::Arrow) {
        painter.mask(*arrow_, now.ink);
    } else if (content_ != Content::Text) {
        painter.rect({x - 9, y - 1.5f, 18, 3}, now.ink);
        if (content_ == Content::Plus) painter.rect({x - 1.5f, y - 9, 3, 18}, now.ink);
    } else {
        const TextStyle style = {.size = label_.size, .color = now.ink, .align = Align::Center, .weight = Weight::Wide};
        const float shift = label_.second != 0 ? kLinePitch / 2 : 0;
        painter.text(label_.text, x, y - shift, style);
        if (label_.second != 0) painter.text(label_.text + label_.second, x, y + shift, style);
    }
}

}  // namespace ui
