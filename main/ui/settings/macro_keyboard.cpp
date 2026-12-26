#include "settings/macro_keyboard.h"

#include <iterator>
#include <string_view>

namespace ui {
namespace {

constexpr float kMargin = 16, kGap = 6;
constexpr float kTop = 204, kRowPitch = 67.5f;
constexpr float kUnit = (kWidth - 2 * kMargin + kGap) / 12;

// The space is two units wide. The first two rows end with the keys that repeat
constexpr std::string_view kRows[] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL;/-", "ZXCVBNM.+? "};
static_assert(kRows[0].size() + kRows[1].size() + kRows[2].size() + kRows[3].size() == MacroKeyboard::kLetterCount);

struct Place {
    int row, column;
    char letter;
};

constexpr Place place_of(int index) {
    int row = 0;
    while (index >= static_cast<int>(kRows[row].size())) index -= static_cast<int>(kRows[row++].size());
    return {row, index, kRows[row][index]};
}

constexpr Rect face(int row, int column, int units = 1) {
    return {kMargin + column * kUnit, kTop + row * kRowPitch, units * kUnit - kGap, kRowPitch - kGap};
}

constexpr Rect face(const Place &place) { return face(place.row, place.column, place.letter == ' ' ? 2 : 1); }

// No gaps between the areas, so no touch is lost
constexpr Rect touch_area(const Rect &face) {
    return {face.x - kGap / 2, face.y - kGap / 2, face.w + kGap, face.h + kGap};
}

}  // namespace

Rect MacroKeyboard::letter_area(int index) { return touch_area(face(place_of(index))); }

void MacroKeyboard::create(lv_obj_t *parent, Action action) {
    action_ = action;
    create_part(parent, {kMargin - kGap / 2, kTop - kGap / 2, 12 * kUnit, std::size(kRows) * kRowPitch});
    lv_obj_set_clickable(obj(), true);
    lv_obj_add_event_cb(obj(), on_touch, LV_EVENT_PRESSED, this);
    delete_.create(obj(), face(0, 10, 2), touch_area(face(0, 10, 2)));
    delete_.set_text("DEL");
    delete_.set_repeating_action({on_key<Press::Delete>, this});
    left_.create(obj(), face(1, 10), touch_area(face(1, 10)));
    left_.set_sign(KeySign::Left);
    left_.set_repeating_action({on_key<Press::Left>, this});
    right_.create(obj(), face(1, 11), touch_area(face(1, 11)));
    right_.set_sign(KeySign::Right);
    right_.set_repeating_action({on_key<Press::Right>, this});
}

void MacroKeyboard::show_semicolon(bool possible) {
    if (possible == semicolon_) return;
    semicolon_ = possible;
    for (int i = 0; i < kLetterCount; i++) {
        if (place_of(i).letter == ';') redraw(face(place_of(i)));
    }
}

void MacroKeyboard::on_touch(lv_event_t *event) {
    const MacroKeyboard &keyboard = *static_cast<MacroKeyboard *>(lv_event_get_user_data(event));
    lv_point_t finger;
    lv_indev_get_point(lv_event_get_indev(event), &finger);
    for (int i = 0; i < kLetterCount; i++) {
        const lv_area_t area = to_px(letter_area(i));
        if (finger.x < area.x1 || finger.x > area.x2 || finger.y < area.y1 || finger.y > area.y2) continue;
        const char letter = place_of(i).letter;
        if (letter != ';' || keyboard.semicolon_) keyboard.action_(Press::Letter, letter);
        return;
    }
}

void MacroKeyboard::draw(Painter &painter) const {
    for (int i = 0; i < kLetterCount; i++) {
        const Place place = place_of(i);
        const Rect key = face(place);
        if (!painter.visible(to_px(key))) continue;
        const bool possible = place.letter != ';' || semicolon_;
        const lv_color_t ink = possible ? color::kValue : color::kOff;
        const float x = key.x + key.w / 2, y = key.y + key.h / 2;
        painter.rect(key, possible ? color::kKey : color::kPanel);
        if (place.letter == '-' || place.letter == '+') {
            painter.rect({x - 9, y - 1.5f, 18, 3}, ink);
            if (place.letter == '+') painter.rect({x - 1.5f, y - 9, 3, 18}, ink);
        } else if (place.letter == ' ') {
            painter.text("SPACE", x, y, {.size = TextSize::k20, .color = ink, .align = Align::Center, .weight = Weight::Wide});
        } else {
            const char text[] = {place.letter, 0};
            if (place.letter == '.') {  // Hard to see in the size of the letters
                painter.text(text, x, y - 0.7f, {.size = TextSize::k40, .color = ink, .align = Align::Center});
            } else {
                painter.text(text, x, y, {.size = TextSize::k26, .color = ink, .align = Align::Center, .weight = Weight::Wide});
            }
        }
    }
}

}  // namespace ui
