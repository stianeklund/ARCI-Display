#include "settings/remote_keyboard.h"

#include <string_view>

#include "settings/keyboard_layout.h"

namespace ui {
namespace {

using keyboard_layout::face;
using keyboard_layout::touch_area;

constexpr int kLayers = 3;
// In the order of KeyboardLayer. The first two rows end with the keys that repeat
constexpr std::string_view kLetters[kLayers][keyboard_layout::kRows] = {
    {"1234567890", "qwertyuiop", "asdfghjkl-_@", "zxcvbnm."},
    {"1234567890", "QWERTYUIOP", "ASDFGHJKL-_@", "ZXCVBNM."},
    {"1234567890", "!\"#$%&'()*", "+,/:;<=>?-_~", "[\\]^`{|}"},
};
constexpr int kLastRowStart = 2;  // Its column. The key at its left is two units wide

struct Place {
    int row, column;
    char letter;
};

Place place_of(KeyboardLayer layer, int index) {
    const auto &rows = kLetters[static_cast<size_t>(layer)];
    int row = 0;
    while (index >= static_cast<int>(rows[row].size())) index -= static_cast<int>(rows[row++].size());
    return {row, row == keyboard_layout::kRows - 1 ? index + kLastRowStart : index, rows[row][index]};
}

Rect key_face(const Place &place) { return face(place.row, place.column); }

}  // namespace

int RemoteKeyboard::letter_count(KeyboardLayer layer) {
    int count = 0;
    for (const std::string_view row : kLetters[static_cast<size_t>(layer)]) count += static_cast<int>(row.size());
    return count;
}

char RemoteKeyboard::letter(KeyboardLayer layer, int index) { return place_of(layer, index).letter; }

Rect RemoteKeyboard::letter_area(KeyboardLayer layer, int index) { return touch_area(key_face(place_of(layer, index))); }

void RemoteKeyboard::create(lv_obj_t *parent, Action action) {
    action_ = action;
    create_part(parent, keyboard_layout::kArea);
    lv_obj_set_clickable(obj(), true);
    lv_obj_add_event_cb(obj(), on_touch, LV_EVENT_PRESSED, this);
    const auto key = [this](Key &which, const Rect &at) { which.create(obj(), at, touch_area(at)); };
    key(delete_, face(0, 10, 2));
    delete_.set_text("BKSP");
    delete_.set_repeating_action({on_key<Press::Delete>, this});
    key(left_, face(1, 10));
    left_.set_sign(KeySign::Left);
    left_.set_repeating_action({on_key<Press::Left>, this});
    key(right_, face(1, 11));
    right_.set_sign(KeySign::Right);
    right_.set_repeating_action({on_key<Press::Right>, this});
    key(shift_, face(3, 0, 2));
    shift_.set_text("SHIFT");
    shift_.set_action(Trigger::Press, {on_shift, this});
    key(signs_, face(3, 10, 2));
    signs_.set_text("#+=");
    signs_.set_action(Trigger::Press, {on_key<Press::Signs>, this});
}

// Among the signs there are no capitals, so the key is the space
void RemoteKeyboard::on_shift(void *context) {
    const RemoteKeyboard &keyboard = *static_cast<RemoteKeyboard *>(context);
    if (keyboard.layer_ != KeyboardLayer::Symbols) keyboard.action_(Press::Shift, 0);
    else if (allowed_in(keyboard.field_, ' ')) keyboard.action_(Press::Letter, ' ');
}

void RemoteKeyboard::show(KeyboardLayer layer, RemoteField field) {
    if (layer != layer_ || field != field_) redraw();
    layer_ = layer;
    field_ = field;
    const bool signs = layer == KeyboardLayer::Symbols;
    const bool space = allowed_in(field, ' ');
    shift_.set_text(signs ? "SPACE" : "SHIFT");
    shift_.set_look(signs && !space                    ? KeyLook::Dim
                    : layer == KeyboardLayer::Upper    ? KeyLook::Selected
                                                       : KeyLook::Plain,
                    !signs || space);
    signs_.set_text(signs ? "ABC" : "#+=");
}

void RemoteKeyboard::on_touch(lv_event_t *event) {
    const RemoteKeyboard &keyboard = *static_cast<RemoteKeyboard *>(lv_event_get_user_data(event));
    lv_point_t finger;
    lv_indev_get_point(lv_event_get_indev(event), &finger);
    for (int i = 0; i < letter_count(keyboard.layer_); i++) {
        const lv_area_t area = to_px(letter_area(keyboard.layer_, i));
        if (finger.x < area.x1 || finger.x > area.x2 || finger.y < area.y1 || finger.y > area.y2) continue;
        const char letter = place_of(keyboard.layer_, i).letter;
        if (allowed_in(keyboard.field_, letter)) keyboard.action_(Press::Letter, letter);
        return;
    }
}

void RemoteKeyboard::draw(Painter &painter) const {
    for (int i = 0; i < letter_count(layer_); i++) {
        const Place place = place_of(layer_, i);
        const Rect key = key_face(place);
        if (!painter.visible(to_px(key))) continue;
        const bool possible = allowed_in(field_, place.letter);
        const bool small = place.letter == '.' || place.letter == ',';  // Hard to see in the size of the letters
        painter.rect(key, possible ? color::kKey : color::kPanel);
        const char text[] = {place.letter, 0};
        painter.text(text, key.x + key.w / 2, key.y + key.h / 2,
                     {.size = small ? TextSize::k40 : TextSize::k26,
                      .color = possible ? color::kValue : color::kOff,
                      .align = Align::Center,
                      .weight = small ? Weight::Bold : Weight::Wide});
    }
}

}  // namespace ui
