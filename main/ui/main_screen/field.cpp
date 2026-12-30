#include "main_screen/field.h"

#include <algorithm>
#include <charconv>
#include <cstring>

#include "main_screen/layout.h"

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
constexpr float kLockCentre = 12;  // From the start of the line
constexpr float kLockTextX = 31;
constexpr char kLockText[] = "LOCK";

constexpr float kTouchY = kWordsTouchY + kWordsTouchHeight;
// Both make the area as high as in the mockup, although the panel is higher
constexpr float kTouchBelow = 24;
static_assert(kTouchBelow <= kLineGap);        // The second frequency does not answer
constexpr float kTouchHeightWithoutNames = 133;  // Here its upper edge does

// The one row
constexpr float kRowMarkSize = 36, kRowFrameSize = 38;
constexpr float kRowGap = 9;  // From digits to their square or frame
constexpr float kRowRight = kWidth - kMargin;
constexpr float kRowSecondLeft = kRowRight - kRowFrameSize - kRowGap - frequency_width(DigitFont::Second);
constexpr float kRowMarkX = kMargin + frequency_width(DigitFont::Second) + kRowGap;
constexpr float kRowWordsY = 246;
constexpr float kRowWordsAbove = 18;  // Their touch areas reach down, to leave the frequency its own
constexpr float kRowTouchBelow = 24;
constexpr float kRowLockSize = 24;
constexpr float kChannelPad = 8;  // Around M and the channel, where the square grows for them

constexpr TextStyle kNameStyle = {TextSize::k40, color::kIdle, Align::Right};
constexpr TextStyle kMessageStyle = {TextSize::k20, color::kOn, Align::Left, Weight::Wide};

// High enough for accents and commas
constexpr Rect line_around(float x, float y, float width, TextSize size) {
    const float half = static_cast<float>(size) * 0.7f;
    return {x - 2, y - half, width + 4, 2 * half};
}

}  // namespace

Field::Layout Field::tall_layout(KeyNamesShown names, float bottom) {
    const bool low_row = names == KeyNamesShown::Off, words = names == KeyNamesShown::PressAndHold;
    constexpr float kTogether = kMainHeight + kLineGap + kSecondHeight;
    const float centred = floor_px((kTopPanelHeight + bottom - kTogether) / 2 + 0.5f);
    const float main_y = low_row ? std::min(centred, kBottomRowY - kAboveStrip - kTogether) : centred;
    const float second_y = main_y + kMainHeight + kLineGap;
    const float second_centre = second_y + kSecondHeight / 2;
    const float line_x = words ? kMargin : kLineX;
    const float touch_height = low_row ? kTouchHeightWithoutNames : main_y + kMainHeight + kTouchBelow - kTouchY;
    return {.main = {kLeft, main_y},
            .second = {kSecondLeft, second_y},
            .mark_x = kMarkX,
            .mark_size = kMarkSize,
            .mark_y = main_y + kMainHeight / 2,
            .second_letter = {kMarkCentre, second_centre},
            .frame = kFrameSize,
            .name_right = kDigitsRight,
            .name_width = kNameWidth,
            .line = {line_x, second_centre - (words ? kAboveWords : 0)},
            .message_width = kSecondLeft - line_x - 10,
            .words_y = second_centre,
            .words_right = kSecondLeft,
            .words_above = kWordsTouchHeight / 2,
            .touch = {kLeft, kTouchY, kWidth - 2 * kLeft, touch_height}};
}

Field::Layout Field::row_layout(KeyNamesShown names) {
    const bool words = names == KeyNamesShown::PressAndHold;
    const float top = kRowDigitsBottom - kSecondHeight;
    const float centre = top + kSecondHeight / 2;
    const float touch_bottom = words ? kRowWordsY - kRowWordsAbove : kRowDigitsBottom + kRowTouchBelow;
    return {.row = true,
            .main_font = DigitFont::Second,
            .main = {kMargin, top},
            .second = {kRowSecondLeft, top},
            .leftmost = kMargin,
            .mark_x = kRowMarkX,
            .mark_size = kRowMarkSize,
            .mark_gap = kRowGap,
            .mark_y = centre,
            .letter = TextSize::k28,
            .channel = TextSize::k18,
            .second_letter = {kRowRight - kRowFrameSize / 2, centre},
            .frame = kRowFrameSize,
            .name_right = kRowRight,
            .name_width = kRowRight - kRowSecondLeft,
            .line = {kRowRight, centre},
            .message_width = kRowRight - kRowSecondLeft,
            .words_y = kRowWordsY,
            .words_right = kRowSecondLeft,
            .words_above = kRowWordsAbove,
            .touch = {kMargin, kTouchY, kRowMarkX + kRowMarkSize - kMargin, touch_bottom - kTouchY}};
}

void Field::create(lv_obj_t *parent, KeyNamesShown names, const Actions &actions, bool sound_below) {
    has_words_ = names == KeyNamesShown::PressAndHold;
    bottom_ = names == KeyNamesShown::Off ? kLowBottomRowY : kBottomRowY;
    layout_ = sound_below ? row_layout(names) : tall_layout(names, bottom_);
    mark_x_ = layout_.mark_x;
    mark_width_ = layout_.mark_size;

    main_.create(parent, layout_.main_font, layout_.main.x, layout_.main.y, layout_.leftmost);
    second_.create(parent, DigitFont::Second, layout_.second.x, layout_.second.y);
    create_part(parent, {0, kTopPanelHeight, kWidth, bottom_ - kTopPanelHeight});
    touch_.create(parent, layout_.touch);
    touch_.set_action(Trigger::Press, actions.open_bands);
    if (has_words_) words_.create(parent, layout_.words_y, layout_.words_right, actions.shift_key, layout_.words_above);
}

Rect Field::mark() const { return {mark_x_, layout_.mark_y - layout_.mark_size / 2, mark_width_, layout_.mark_size}; }

Rect Field::frame() const {
    const float size = layout_.frame;
    return {layout_.second_letter.x - size / 2, layout_.second_letter.y - size / 2, size, size};
}

void Field::show(const FieldData &data) {
    const bool on = data.radio != RadioState::Off, link_lost = data.radio == RadioState::NoLink;
    const bool second_shown = data.second_shown && data.memory_channel < 0;
    second_shown_ = second_shown;
    lv_obj_set_hidden(main_.obj(), !on);
    // Not hidden: LVGL would draw all of its area again
    lv_obj_set_clickable(touch_.obj(), on && !link_lost && !data.strip_open && data.typed == nullptr);
    if (has_words_) lv_obj_set_hidden(words_.obj(), !on);
    if (on != radio_on_) {
        radio_on_ = on;
        redraw();
    }
    show_second_frequency();
    if (!on) return;

    if (data.typed != nullptr) {
        main_.show_typed(data.typed, color::kValue);
    } else {
        const bool known = !link_lost && data.main_hz != 0;
        main_.show(data.main_hz, known ? color::kValue : color::kOff);
    }
    if (second_shown) second_.show(data.second_hz, link_lost ? color::kOff : color::kIdle);
    show_mark(data);
    show_second_letter(data, second_shown);
    show_name(data.memory_channel < 0 ? "" : data.memory_name);
    if (has_words_) words_.show(data.shifts, data.radio, !data.strip_open);
    if (layout_.row) {
        show_lock(data.locked);
    } else {
        show_left_line(message_, data.locked);
    }
}

void Field::show_second_frequency() {
    lv_obj_set_hidden(second_.obj(), !radio_on_ || !second_shown_ || message_over_second());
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
    // A wider frequency pushes it to the right
    const float x = std::max(layout_.mark_x, main_.right_edge() + layout_.mark_gap);
    float width = layout_.mark_size;
    if (layout_.row && text[1] != 0) width = std::max(width, text_width(text, layout_.channel) + kChannelPad);
    const bool moved = x != mark_x_ || width != mark_width_;
    if (!moved && strcmp(text, mark_) == 0 && lv_color_eq(color, mark_color_)) return;
    if (moved) redraw(mark());
    mark_x_ = x;
    mark_width_ = width;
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
    fit_text(name, layout_.name_width, kNameStyle.size, text, sizeof text);
    if (strcmp(text, name_) == 0) return;
    const float width = std::max(text_width(text, kNameStyle.size), text_width(name_, kNameStyle.size));
    memcpy(name_, text, sizeof name_);
    redraw(line_around(layout_.name_right - width, layout_.second_letter.y, width, kNameStyle.size));
}

void Field::show_message(const char *message) {
    char text[sizeof message_];
    fit_text(message, layout_.message_width, kMessageStyle.size, text, sizeof text, kMessageStyle.weight);
    if (layout_.row) {
        show_row_message(text);
    } else {
        show_left_line(text, locked_);
    }
}

void Field::show_row_message(const char *text) {
    if (strcmp(text, message_) == 0) return;
    strcpy(message_, text);
    show_second_frequency();
    // All that stands there: the name is the highest of it
    const float width = layout_.name_width;
    redraw(line_around(layout_.name_right - width, layout_.second_letter.y, width, kNameStyle.size));
}

bool Field::lock_in_mark() const { return locked_ && lock_x_ == mark_x_ + mark_width_ / 2; }

void Field::show_lock(bool locked) {
    const float from = mark_x_ + mark_width_;
    const float to = second_shown_ ? std::min(layout_.second.x, second_.left_edge()) : layout_.second.x;
    // Between two frequencies of nine digits there is no room: it takes the place of the letter in the square then
    const float x = to - from >= kRowLockSize ? (from + to) / 2 : mark_x_ + mark_width_ / 2;
    if (locked == locked_ && (!locked || x == lock_x_)) return;
    const auto around = [&](float at) {
        return Rect{at - kRowLockSize / 2 - 2, layout_.mark_y - kRowLockSize / 2 - 2, kRowLockSize + 4, kRowLockSize + 4};
    };
    if (locked_) redraw(around(lock_x_));
    if (locked) redraw(around(x));
    locked_ = locked;
    lock_x_ = x;
}

void Field::show_left_line(const char *text, bool locked) {
    const bool same_text = strcmp(text, message_) == 0;
    const bool had_sign = locked_ && message_[0] == 0, has_sign = locked && text[0] == 0;
    locked_ = locked;
    if (same_text && has_sign == had_sign) return;
    const auto wide = [](const char *line) { return text_width(line, kMessageStyle.size, kMessageStyle.weight); };
    float width = std::max(wide(text), wide(message_));
    if (has_sign || had_sign) width = std::max(width, kLockTextX + wide(kLockText));
    if (!same_text) strcpy(message_, text);
    redraw(line_around(layout_.line.x, layout_.line.y, width, kMessageStyle.size));
}

void Field::draw(Painter &painter) const {
    if (!radio_on_) {
        painter.text("RADIO OFF", kWidth / 2, (kTopPanelHeight + bottom_) / 2,
                     {TextSize::k40, color::kIdle, Align::Center});
        return;
    }
    painter.rect(mark(), mark_color_);
    if (!layout_.row || !lock_in_mark()) {
        painter.text(mark_, mark_x_ + mark_width_ / 2, layout_.mark_y,
                     {mark_[0] == 'M' ? layout_.channel : layout_.letter, color::kValue, Align::Center});
    }
    if (layout_.row && locked_) painter.symbol(Symbol::Lock, lock_x_, layout_.mark_y, SymbolSize::k24, color::kOn);
    if (message_over_second()) {
        painter.text(message_, layout_.line.x, layout_.line.y,
                     {kMessageStyle.size, kMessageStyle.color, Align::Right, kMessageStyle.weight});
        return;
    }
    if (framed_) painter.frame(frame(), color::kTransmit, 3);
    painter.text(second_letter_, layout_.second_letter.x, layout_.second_letter.y,
                 {TextSize::k28, second_letter_color_, Align::Center});
    painter.text(name_, layout_.name_right, layout_.second_letter.y, kNameStyle);
    if (layout_.row) return;
    if (locked_ && message_[0] == 0) {
        painter.symbol(Symbol::Lock, layout_.line.x + kLockCentre, layout_.line.y, SymbolSize::k24, color::kOn);
        painter.text(kLockText, layout_.line.x + kLockTextX, layout_.line.y, kMessageStyle);
    }
    painter.text(message_, layout_.line.x, layout_.line.y, kMessageStyle);
}

}  // namespace ui
