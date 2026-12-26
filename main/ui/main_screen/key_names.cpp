#include "main_screen/key_names.h"

#include <cstring>
#include <iterator>

#include "main_screen/layout.h"

namespace ui {
namespace {

using namespace main_layout;

constexpr const char *kKeyWords[] = {"F1", "F2", "F3", "F4", "F5", "F6"};
constexpr float kCellWidth = kWidth * 148 / 905;  // The keys of the console, seen from the screen
constexpr float kNameWidth = kCellWidth - 14, kHeldWidth = kCellWidth - 18;
constexpr float kOnlyY = kKeyNamesY + 19;
constexpr float kPressedY = kTwoLineNamesY + 22, kHeldY = kTwoLineNamesY + 48;
constexpr TextSize kOnlySize = TextSize::k18, kHeldSize = TextSize::k16;
constexpr TextSize kPressedSizes[] = {TextSize::k22, TextSize::k20, TextSize::k18};

constexpr float centre_x(int key) { return kWidth * (88 + 148 * key) / 905; }
// Room for the ring on Å and for what hangs below Ç
constexpr Rect area_of(int key, float y) { return {centre_x(key) - kNameWidth / 2 - 2, y - 16, kNameWidth + 4, 30}; }

}  // namespace

bool KeyNames::Name::operator==(const Name &other) const {
    return std::strcmp(text, other.text) == 0 && size == other.size && dim == other.dim;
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
    Name next = {.size = two_lines_ ? fitting_size(name, kNameWidth, kPressedSizes, std::size(kPressedSizes)) : kOnlySize,
                 .dim = link_lost_ || !named};
    fit_text(name, kNameWidth, next.size, next.text, sizeof next.text);
    if (next == pressed_[key]) return;
    next.x = centre_x(key) - text_width(next.text, next.size) / 2;
    pressed_[key] = next;
    redraw(area_of(key, two_lines_ ? kPressedY : kOnlyY));
}

void KeyNames::show_held(int key, const char *name) {
    Name next = {.size = kHeldSize, .dim = link_lost_};
    if (name != nullptr) fit_text(name, kHeldWidth, next.size, next.text, sizeof next.text);
    if (next == held_[key]) return;
    next.x = centre_x(key) - text_width(next.text, next.size) / 2;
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
            const float divider = floor_px(centre_x(i) - kCellWidth / 2 + 0.5f);  // On a whole logical unit
            painter.rect({divider, top + gap, 1, kHeight - top - 2 * gap}, color::kLine);
        }
        const Name &pressed = pressed_[i], &held = held_[i];
        if (painter.visible(to_px(area_of(i, pressed_y)))) {
            painter.text(pressed.text, pressed.x, pressed_y, {.size = pressed.size, .color = pressed.dim ? color::kOff : color::kValue});
        }
        if (two_lines_ && painter.visible(to_px(area_of(i, kHeldY)))) {
            painter.text(held.text, held.x, kHeldY, {.size = held.size, .color = held.dim ? color::kOff : color::kIdle});
        }
    }
}

}  // namespace ui
