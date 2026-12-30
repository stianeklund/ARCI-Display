#include "main_screen/key_names.h"

#include <cstring>

#include "main_screen/layout.h"

namespace ui {
namespace {

using namespace main_layout;

constexpr const char *kKeyWords[] = {"F1", "F2", "F3", "F4", "F5", "F6"};
constexpr float kCellWidth = kWidth * 148 / 905;  // The keys of the console, seen from the screen
constexpr float kNameWidth = kCellWidth - 12;
constexpr float kOnlyY = kKeyNamesY + 19;
constexpr float kPressedY = kTwoLineNamesY + 22, kHeldY = kTwoLineNamesY + 48;
// The larger ones when two lines are shown, where the names of the other line are 16
constexpr TextSize kOnlySizes[] = {TextSize::k18, TextSize::k16}, kHeldSizes[] = {TextSize::k16};
constexpr TextSize kPressedSizes[] = {TextSize::k22, TextSize::k20, TextSize::k18, TextSize::k16};

constexpr float center_x(int key) { return kWidth * (88 + 148 * key) / 905; }
// Room for the ring on Å and for what hangs below Ç
constexpr Rect area_of(int key, float y) { return {center_x(key) - kNameWidth / 2 - 2, y - 16, kNameWidth + 4, 30}; }

}  // namespace

bool KeyNames::Name::operator==(const Name &other) const {
    return std::strcmp(text, other.text) == 0 && letters == other.letters && dim == other.dim;
}

void KeyNames::create(lv_obj_t *parent, KeyNamesShown shown) {
    two_lines_ = shown == KeyNamesShown::PressAndHold;
    const float top = two_lines_ ? kTwoLineNamesY : kKeyNamesY;
    create_part(parent, {0, top, kWidth, kHeight - top});
    lv_obj_set_style_bg_color(obj(), color::kPanel, 0);
    lv_obj_set_style_bg_opa(obj(), LV_OPA_COVER, 0);
}

void KeyNames::show(const KeyNamesValues &values) {
    // One area instead of one for each name
    const bool off = values.radio == RadioState::Off, link_lost = values.radio == RadioState::NoLink;
    if (off != radio_off_ || link_lost != link_lost_) redraw();
    radio_off_ = off;
    link_lost_ = link_lost;
    if (off) return;
    for (int i = 0; i < KeyNamesValues::kKeys; i++) {
        show_pressed(i, values.pressed[i]);
        if (two_lines_) show_held(i, values.held[i]);
    }
}

void KeyNames::show_pressed(int key, const char *name) {
    const bool named = name != nullptr && name[0] != 0;
    if (!named) name = kKeyWords[key];
    const std::span<const TextSize> sizes = two_lines_ ? std::span<const TextSize>(kPressedSizes) : kOnlySizes;
    Name next = {.letters = fitting_letters(name, kNameWidth, sizes), .dim = link_lost_ || !named};
    fit_text(name, kNameWidth, next.letters.size, next.text, sizeof next.text, next.letters.weight);
    if (next == pressed_[key]) return;
    next.x = center_x(key) - text_width(next.text, next.letters.size, next.letters.weight) / 2;
    pressed_[key] = next;
    redraw(area_of(key, two_lines_ ? kPressedY : kOnlyY));
}

void KeyNames::show_held(int key, const char *name) {
    if (name == nullptr) name = "";
    Name next = {.letters = fitting_letters(name, kNameWidth, kHeldSizes), .dim = link_lost_};
    fit_text(name, kNameWidth, next.letters.size, next.text, sizeof next.text, next.letters.weight);
    if (next == held_[key]) return;
    next.x = center_x(key) - text_width(next.text, next.letters.size, next.letters.weight) / 2;
    held_[key] = next;
    redraw(area_of(key, kHeldY));
}

void KeyNames::draw(Painter &painter) const {
    if (radio_off_) return;
    const float top = two_lines_ ? kTwoLineNamesY : kKeyNamesY, pressed_y = two_lines_ ? kPressedY : kOnlyY;
    const float gap = two_lines_ ? 10 : 9;  // Above and below the lines between the keys
    painter.rect({0, top, kWidth, 1}, color::kLine);
    for (int i = 0; i < KeyNamesValues::kKeys; i++) {
        if (i > 0) {
            const float divider = floor_px(center_x(i) - kCellWidth / 2 + 0.5f);  // On a whole logical unit
            painter.rect({divider, top + gap, 1, kHeight - top - 2 * gap}, color::kLine);
        }
        const Name &pressed = pressed_[i], &held = held_[i];
        if (painter.visible(to_px(area_of(i, pressed_y)))) {
            painter.text(pressed.text, pressed.x, pressed_y, {.size = pressed.letters.size, .color = pressed.dim ? color::kOff : color::kValue, .weight = pressed.letters.weight});
        }
        if (two_lines_ && painter.visible(to_px(area_of(i, kHeldY)))) {
            painter.text(held.text, held.x, kHeldY, {.size = held.letters.size, .color = held.dim ? color::kOff : color::kIdle, .weight = held.letters.weight});
        }
    }
}

}  // namespace ui
