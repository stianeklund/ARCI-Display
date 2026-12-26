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
constexpr float kAboveStrip = 14;  // A strip opens over a low bottom row. It must not touch the frequencies

constexpr float kLeft =
    floor_px((kWidth - frequency_width(DigitFont::Main) - kMarkGap - kMarkSize) / 2 + 0.5f);
constexpr float kDigitsRight = kLeft + frequency_width(DigitFont::Main);
constexpr float kSecondLeft = kDigitsRight - frequency_width(DigitFont::Second);
constexpr float kMarkX = kDigitsRight + kMarkGap;
constexpr float kMarkCentre = kMarkX + kMarkSize / 2;

constexpr float kLineX = kLeft + 8;
constexpr float kAboveWords = 28;  // The line, when SPLIT, RIT and XIT have its place
constexpr float kNameWidth = kDigitsRight - kMargin - 150;
constexpr float kLockSize = 24;
constexpr float kLockTextX = 31;  // After the lock
constexpr char kLockText[] = "LOCK";

constexpr float kTouchY = kWordsTouchY + kWordsTouchHeight;
// Both make the area as high as in the mockup, although the panel is higher
constexpr float kTouchBelow = 24;
static_assert(kTouchBelow <= kLineGap);        // The second frequency does not answer
constexpr float kTouchHeightWithoutNames = 133;  // Here its upper edge does

constexpr TextStyle kNameStyle = {TextSize::k40, color::kIdle, Align::Right};
constexpr TextStyle kMessageStyle = {TextSize::k20, color::kOn};

// High enough for accents and commas
constexpr Rect line_around(float x, float y, float width, TextSize size) {
    const float half = static_cast<float>(size) * 0.7f;
    return {x - 2, y - half, width + 4, 2 * half};
}

}  // namespace

void Field::create(lv_obj_t *parent, KeyNamesShown names, const Actions &actions) {
    const bool low_row = names == KeyNamesShown::Off;
    has_words_ = names == KeyNamesShown::PressAndHold;
    bottom_ = low_row ? kLowBottomRowY : kBottomRowY;
    constexpr float kTogether = kMainHeight + kLineGap + kSecondHeight;
    const float centred = floor_px((kTopPanelHeight + bottom_ - kTogether) / 2 + 0.5f);
    main_y_ = low_row ? std::min(centred, kBottomRowY - kAboveStrip - kTogether) : centred;
    line_x_ = has_words_ ? kMargin : kLineX;
    line_y_ = second_centre() - (has_words_ ? kAboveWords : 0);

    main_.create(parent, DigitFont::Main, kLeft, main_y_);
    second_.create(parent, DigitFont::Second, kSecondLeft, main_y_ + kMainHeight + kLineGap);
    create_part(parent, {0, kTopPanelHeight, kWidth, bottom_ - kTopPanelHeight});
    const float touch_height = low_row ? kTouchHeightWithoutNames : main_y_ + kMainHeight + kTouchBelow - kTouchY;
    touch_.create(parent, {kLeft, kTouchY, kWidth - 2 * kLeft, touch_height});
    touch_.set_action(Trigger::Press, actions.open_bands);
    if (has_words_) words_.create(parent, second_centre(), kSecondLeft, actions.shift_key);
    make_icon(lock_, Icon::Lock, line_x_, line_y_ - kLockSize / 2, kLockSize);
}

float Field::second_centre() const { return main_y_ + kMainHeight + kLineGap + kSecondHeight / 2; }
Rect Field::mark() const { return {kMarkX, main_y_ + (kMainHeight - kMarkSize) / 2, kMarkSize, kMarkSize}; }
Rect Field::frame() const { return {kMarkCentre - kFrameSize / 2, second_centre() - kFrameSize / 2, kFrameSize, kFrameSize}; }

void Field::show(const FieldData &data) {
    const bool on = data.radio != RadioState::Off, link_lost = data.radio == RadioState::NoLink;
    const bool second_shown = data.second_shown && data.memory_channel < 0;
    lv_obj_set_hidden(main_.obj(), !on);
    lv_obj_set_hidden(second_.obj(), !on || !second_shown);
    // Not hidden: LVGL would draw all of its area again
    lv_obj_set_clickable(touch_.obj(), on && !link_lost && !data.strip_open && data.typed == nullptr);
    if (has_words_) lv_obj_set_hidden(words_.obj(), !on);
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
    if (has_words_) words_.show(data.shifts, data.radio, !data.strip_open);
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
    redraw(mark());
}

void Field::show_second_letter(const FieldData &data, bool shown) {
    const char letter = shown ? data.second_vfo : '\0';
    const lv_color_t color = data.radio == RadioState::NoLink ? color::kOff : color::kValue;
    const bool framed = shown && data.shifts.split.value_or(false) && data.radio == RadioState::Receive;
    if (letter == second_letter_[0] && framed == framed_ && lv_color_eq(color, second_letter_color_)) return;
    second_letter_[0] = letter;
    second_letter_color_ = color;
    framed_ = framed;
    redraw(frame());
}

void Field::show_name(const char *name) {
    char text[sizeof name_];
    fit_text(name, kNameWidth, kNameStyle.size, text, sizeof text);
    if (strcmp(text, name_) == 0) return;
    const float width = std::max(text_width(text, kNameStyle.size), text_width(name_, kNameStyle.size));
    memcpy(name_, text, sizeof name_);
    redraw(line_around(kDigitsRight - width, second_centre(), width, kNameStyle.size));
}

void Field::show_message(const char *message) {
    char text[sizeof message_];
    fit_text(message, kSecondLeft - line_x_ - 10, kMessageStyle.size, text, sizeof text);
    show_left_line(text, locked_);
}

void Field::show_left_line(const char *text, bool locked) {
    const bool same_text = strcmp(text, message_) == 0;
    const bool had_sign = locked_ && message_[0] == 0, has_sign = locked && text[0] == 0;
    locked_ = locked;
    if (same_text && has_sign == had_sign) return;
    float width = std::max(text_width(text, kMessageStyle.size), text_width(message_, kMessageStyle.size));
    if (has_sign || had_sign) width = std::max(width, kLockTextX + text_width(kLockText, kMessageStyle.size));
    if (!same_text) strcpy(message_, text);
    redraw(line_around(line_x_, line_y_, width, kMessageStyle.size));
}

void Field::draw(Painter &painter) const {
    if (!radio_on_) {
        painter.text("RADIO OFF", kWidth / 2, (kTopPanelHeight + bottom_) / 2,
                     {TextSize::k40, color::kIdle, Align::Center});
        return;
    }
    painter.rect(mark(), mark_color_);
    painter.text(mark_, kMarkCentre, main_y_ + kMainHeight / 2,
                 {mark_[0] == 'M' ? TextSize::k24 : TextSize::k40, color::kValue, Align::Center});
    if (framed_) painter.frame(frame(), color::kTransmit, 3);
    painter.text(second_letter_, kMarkCentre, second_centre(), {TextSize::k28, second_letter_color_, Align::Center});
    painter.text(name_, kDigitsRight, second_centre(), kNameStyle);
    if (locked_ && message_[0] == 0) {
        painter.mask(lock_, color::kOn);
        painter.text(kLockText, line_x_ + kLockTextX, line_y_, kMessageStyle);
    }
    painter.text(message_, line_x_, line_y_, kMessageStyle);
}

}  // namespace ui
