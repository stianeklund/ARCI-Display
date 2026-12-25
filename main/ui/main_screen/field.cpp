#include "main_screen/field.h"

#include <algorithm>
#include <charconv>
#include <cstring>

#include "main_screen/layout.h"
#include "theme/icons.h"

namespace ui {
namespace {

using namespace main_layout;

constexpr float kMainHeight = digit_height(DigitFont::Main);
constexpr float kSecondHeight = digit_height(DigitFont::Second);
constexpr float kMarkSize = 56;
constexpr float kMarkGap = 18;
constexpr float kLineGap = kWide ? 26 : 24;
constexpr float kFrameSize = 44;

constexpr float kLeft =
    floor_px((kWidth - frequency_width(DigitFont::Main) - kMarkGap - kMarkSize) / 2 + 0.5f);
constexpr float kDigitsRight = kLeft + frequency_width(DigitFont::Main);
constexpr float kMainY =
    floor_px((kTopPanelHeight + kBottomRowY - kMainHeight - kLineGap - kSecondHeight) / 2 + 0.5f);
constexpr float kSecondLeft = kDigitsRight - frequency_width(DigitFont::Second);
constexpr float kSecondY = kMainY + kMainHeight + kLineGap;
constexpr float kSecondCentre = kSecondY + kSecondHeight / 2;

constexpr Rect kMark = {kDigitsRight + kMarkGap, kMainY + (kMainHeight - kMarkSize) / 2, kMarkSize, kMarkSize};
constexpr float kMarkCentre = kMark.x + kMarkSize / 2;
constexpr Rect kFrame = {kMarkCentre - kFrameSize / 2, kSecondCentre - kFrameSize / 2, kFrameSize, kFrameSize};

constexpr float kMessageX = kLeft + 8;
constexpr float kMessageWidth = kSecondLeft - kMessageX - 10;
constexpr float kNameWidth = kDigitsRight - kMargin - 150;
constexpr float kLockSize = 24;
constexpr float kLockTextX = kMessageX + 31;
constexpr char kLockText[] = "LOCK";

constexpr float kTouchY = kWordsTouchY + kWordsTouchHeight;
constexpr float kTouchBelow = 24;  // Makes the area as high as in the mockup, although the panel is higher
constexpr Rect kTouch = {kLeft, kTouchY, kWidth - 2 * kLeft, kMainY + kMainHeight + kTouchBelow - kTouchY};
static_assert(kTouchBelow <= kLineGap);  // The second frequency does not answer

constexpr TextStyle kNameStyle = {TextSize::k40, color::kIdle, Align::Right};
constexpr TextStyle kMessageStyle = {TextSize::k20, color::kOn};

// High enough for accents and commas
constexpr Rect line_around(float x, float y, float width, TextSize size) {
    const float half = static_cast<float>(size) * 0.7f;
    return {x - 2, y - half, width + 4, 2 * half};
}

}  // namespace

void Field::create(lv_obj_t *parent, Action open_bands) {
    main_.create(parent, DigitFont::Main, kLeft, kMainY);
    second_.create(parent, DigitFont::Second, kSecondLeft, kSecondY);
    create_part(parent, {0, kTopPanelHeight, kWidth, kBottomRowY - kTopPanelHeight});
    touch_.create(parent, kTouch);
    touch_.set_action(Trigger::Press, open_bands);
    make_icon(lock_, Icon::Lock, kMessageX, kSecondCentre - kLockSize / 2, kLockSize);
}

void Field::show(const FieldData &data) {
    const bool on = data.radio != RadioState::Off, link_lost = data.radio == RadioState::NoLink;
    const bool second_shown = data.second_shown && data.memory_channel < 0;
    lv_obj_set_hidden(main_.obj(), !on);
    lv_obj_set_hidden(second_.obj(), !on || !second_shown);
    // Not hidden: LVGL would draw all of its area again
    lv_obj_set_clickable(touch_.obj(), on && !link_lost && !data.strip_open && data.typed == nullptr);
    if (on != radio_on_) {
        radio_on_ = on;
        redraw();
    }
    if (!on) return;

    if (data.typed != nullptr) {
        main_.show_typed(data.typed, color::kValue);
    } else {
        const bool known = !link_lost && data.main_hz != 0;
        main_.show(data.main_hz, known ? color::kValue : color::kOff);
        main_.show_step(known ? data.step_digit : -1, data.radio == RadioState::Transmit ? color::kTransmit : color::kValue);
    }
    if (second_shown) second_.show(data.second_hz, link_lost ? color::kOff : color::kIdle);
    show_mark(data);
    show_second_letter(data, second_shown);
    show_name(data.memory_channel < 0 ? "" : data.memory_name);
    show_left_line(message_, data.locked);
}

void Field::show_mark(const FieldData &data) {
    char text[sizeof mark_] = {data.main_vfo};
    if (data.memory_channel >= 0) {
        text[0] = 'M';
        std::to_chars(text + 1, text + sizeof text - 1, data.memory_channel);
    }
    const bool known = data.main_hz != 0 || data.memory_channel >= 0;
    const lv_color_t color = data.radio == RadioState::NoLink || !known ? color::kKey
                             : data.radio == RadioState::Transmit ? color::kTransmit
                                                                  : color::kMeasure;
    if (strcmp(text, mark_) == 0 && lv_color_eq(color, mark_color_)) return;
    memcpy(mark_, text, sizeof mark_);
    mark_color_ = color;
    redraw(kMark);
}

void Field::show_second_letter(const FieldData &data, bool shown) {
    const char letter = shown ? data.second_vfo : '\0';
    const lv_color_t color = data.radio == RadioState::NoLink ? color::kOff : color::kValue;
    const bool framed = shown && data.split && data.radio == RadioState::Receive;
    if (letter == second_letter_[0] && framed == framed_ && lv_color_eq(color, second_letter_color_)) return;
    second_letter_[0] = letter;
    second_letter_color_ = color;
    framed_ = framed;
    redraw(kFrame);
}

void Field::show_name(const char *name) {
    char text[sizeof name_];
    fit_text(name, kNameWidth, kNameStyle.size, text, sizeof text);
    if (strcmp(text, name_) == 0) return;
    const float width = std::max(text_width(text, kNameStyle.size), text_width(name_, kNameStyle.size));
    memcpy(name_, text, sizeof name_);
    redraw(line_around(kDigitsRight - width, kSecondCentre, width, kNameStyle.size));
}

void Field::show_message(const char *message) {
    char text[sizeof message_];
    fit_text(message, kMessageWidth, kMessageStyle.size, text, sizeof text);
    show_left_line(text, locked_);
}

void Field::show_left_line(const char *text, bool locked) {
    const bool same_text = strcmp(text, message_) == 0;
    const bool had_sign = locked_ && message_[0] == 0, has_sign = locked && text[0] == 0;
    locked_ = locked;
    if (same_text && has_sign == had_sign) return;
    float width = std::max(text_width(text, kMessageStyle.size), text_width(message_, kMessageStyle.size));
    if (has_sign || had_sign) width = std::max(width, kLockTextX - kMessageX + text_width(kLockText, kMessageStyle.size));
    if (!same_text) strcpy(message_, text);
    redraw(line_around(kMessageX, kSecondCentre, width, kMessageStyle.size));
}

void Field::draw(Painter &painter) const {
    if (!radio_on_) {
        painter.text("RADIO OFF", kWidth / 2, (kTopPanelHeight + kBottomRowY) / 2,
                     {TextSize::k40, color::kIdle, Align::Center});
        return;
    }
    painter.rect(kMark, mark_color_);
    painter.text(mark_, kMarkCentre, kMark.y + kMarkSize / 2,
                 {mark_[0] == 'M' ? TextSize::k24 : TextSize::k40, color::kValue, Align::Center});
    if (framed_) painter.frame(kFrame, color::kTransmit, 3);
    painter.text(second_letter_, kMarkCentre, kSecondCentre, {TextSize::k28, second_letter_color_, Align::Center});
    painter.text(name_, kDigitsRight, kSecondCentre, kNameStyle);
    if (locked_ && message_[0] == 0) {
        painter.mask(lock_, color::kOn);
        painter.text(kLockText, kLockTextX, kSecondCentre, kMessageStyle);
    }
    painter.text(message_, kMessageX, kSecondCentre, kMessageStyle);
}

}  // namespace ui
