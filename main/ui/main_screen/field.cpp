#include "main_screen/field.h"

#include <algorithm>
#include <charconv>
#include <cstring>

#include "main_screen/layout.h"

namespace ui {
namespace {

using namespace main_layout;
using Kind = FieldLayout::Kind;

constexpr float kLockCenter = 12;  // From the start of the line
constexpr float kLockTextX = 31;
constexpr char kLockText[] = "LOCK";

constexpr float kLockSize = 24;
constexpr float kLockSlack = 0.5f;  // Room that is as wide as the symbol, but for rounding
constexpr float kChannelPad = 8;  // Around M and the channel, where the square grows for them

constexpr TextStyle kMessageStyle = {TextSize::k20, color::kOn, Align::Left, Weight::Wide};
constexpr TextSize kMessageSizes[] = {TextSize::k20, TextSize::k18, TextSize::k16};  // In the narrow places at the top
// In the square at the top, which gets smaller under nine digits
constexpr TextSize kLetterSizes[] = {TextSize::k28, TextSize::k22, TextSize::k18, TextSize::k16};
constexpr TextSize kChannelSizes[] = {TextSize::k18, TextSize::k16};

// High enough for accents and commas
constexpr Rect line_around(float x, float y, float width, TextSize size) {
    const float half = static_cast<float>(size) * 0.7f;
    return {x - 2, y - half, width + 4, 2 * half};
}

}  // namespace

void Field::create(lv_obj_t *parent, KeyNamesShown names, Waterfall waterfall, MetersAtTop meters,
                   const Actions &actions, DeckSize deck) {
    has_words_ = has_shift_words(names, waterfall);
    bottom_ = has_bottom_line(names, waterfall, deck) ? line_top(names)
              : names_at_bottom(names)                ? kBottomRowY
                                                      : kLowBottomRowY;
    layout_ = field_layout(names, waterfall, meters, bottom_);
    mark_x_ = layout_.mark_x;
    mark_width_ = layout_.mark_size;

    const bool top = layout_.kind == Kind::Top;
    main_.create(parent, layout_.main_font, layout_.main.x, layout_.main.y, layout_.leftmost);
    second_.create(parent, layout_.second_font, layout_.second.x, layout_.second.y, layout_.second_leftmost);
    const float from = top ? 0 : kTopPanelHeight;
    create_part(parent, {0, from, kWidth, bottom_ - from});
    if (waterfall != Waterfall::Off) {
        // At the top a tap on the sound opens the filter choice. Before touch_, so that the frequency keeps what it has
        // of the small sound
        sound_touch_.create(parent, top ? layout_.filter_touch : sound_area(names, waterfall, deck).area);
        sound_touch_.set_actions(top ? actions.open_filter : Action{}, actions.open_sound);
    }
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
    set_transmit(data.radio == RadioState::Transmit);
    lv_obj_set_hidden(main_.obj(), !on);
    // Not hidden: LVGL would draw all of its area again
    const bool touch = on && !link_lost && !data.strip_open;
    lv_obj_set_clickable(touch_.obj(), touch && data.typed == nullptr);
    if (sound_touch_.obj() != nullptr) lv_obj_set_clickable(sound_touch_.obj(), touch);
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
    if (layout_.kind == Kind::Tall) {
        show_left_line(message_, data.locked);
    } else {
        show_lock(data.locked);
    }
}

FieldTakes Field::takes() const {
    if (layout_.kind != Kind::Top) return {};
    const bool second = radio_on_ && (layout_.second_on_transmit || !transmit_) && (second_shown_ || name_[0] != 0);
    return {.message = message_[0] != 0, .second = second};
}

void Field::set_value_shown(bool shown) {
    if (layout_.kind != Kind::Top || shown == value_shown_) return;
    value_shown_ = shown;
    show_second_frequency();
    redraw_second_place();
}

void Field::set_transmit(bool transmit) {
    if (transmit == transmit_) return;
    // A message and the second frequency may stand elsewhere then
    const bool moves = layout_.kind == Kind::Top && !layout_.second_on_transmit;
    if (moves) redraw_second_place();
    transmit_ = transmit;
    if (moves) redraw_second_place();
}

bool Field::second_hidden() const {
    return layout_.kind == Kind::Top && (value_shown_ || (!layout_.second_on_transmit && transmit_));
}

void Field::show_second_frequency() {
    lv_obj_set_hidden(second_.obj(), !radio_on_ || !second_shown_ || message_over_second() || second_hidden());
}

// The letter in its frame, the name and the message
void Field::redraw_second_place() {
    redraw(frame());
    redraw_line(layout_.name, layout_.name.width, layout_.name_size);
    redraw_line(message_line(), message_line().width, layout_.name_size);
}

void Field::redraw_line(const FieldLine &line, float width, TextSize size) {
    const float x = line.align == Align::Right ? line.at.x - width : line.at.x;
    redraw(line_around(x, line.at.y, width, size));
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
    float width = layout_.mark_size;
    if (layout_.kind != Kind::Tall && text[1] != 0) width = std::max(width, text_width(text, layout_.channel) + kChannelPad);
    // A wider frequency pushes it to the right
    const float least = main_.right_edge() + layout_.mark_gap;
    float x = std::max(layout_.mark_x, least);
    if (layout_.mark_right > 0) {
        x = std::max(layout_.mark_right - width, least);
        width = layout_.mark_right - x;
    }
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
    const TextSize size = layout_.name_size;
    char text[sizeof name_];
    fit_text(name, layout_.name.width, size, text, sizeof text);
    if (strcmp(text, name_) == 0) return;
    const float width = std::max(text_width(text, size), text_width(name_, size));
    memcpy(name_, text, sizeof name_);
    redraw_line(layout_.name, width, size);
}

void Field::show_message(const char *message) {
    const float width = layout_.message.width;
    Letters letters = {kMessageStyle.size, kMessageStyle.weight};
    if (layout_.kind == Kind::Top) letters = fitting_letters(message, width, kMessageSizes);
    char text[sizeof message_];
    fit_text(message, width, letters.size, text, sizeof text, letters.weight);
    if (layout_.kind == Kind::Tall) {
        show_left_line(text, locked_);
    } else {
        message_letters_ = letters;
        show_line_message(text);
    }
}

void Field::show_line_message(const char *text) {
    if (strcmp(text, message_) == 0) return;
    strcpy(message_, text);
    show_second_frequency();
    // All that stands there: the name is the highest of it
    redraw_second_place();
}

bool Field::lock_in_mark() const { return locked_ && lock_x_ == mark_x_ + mark_width_ / 2; }

void Field::show_lock(bool locked) {
    if (!locked && !locked_) return;
    float from = mark_x_ + mark_width_;
    float to = second_shown_ ? std::min(layout_.second.x, second_.left_edge()) : layout_.second.x;
    float room = kLockSize;
    if (layout_.kind == Kind::Top) {  // Between the last digit and the square
        from = main_.right_edge();
        to = mark_x_;
        room -= kLockSlack;
    }
    // With nine digits there is no room: it takes the place of the letter in the square then
    const float x = to - from >= room ? (from + to) / 2 : mark_x_ + mark_width_ / 2;
    if (locked == locked_ && (!locked || x == lock_x_)) return;
    const auto around = [&](float at) {
        return Rect{at - kLockSize / 2 - 2, layout_.mark_y - kLockSize / 2 - 2, kLockSize + 4, kLockSize + 4};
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
    redraw_line(layout_.message, width, kMessageStyle.size);
}

void Field::draw_mark(Painter &painter) const {
    painter.rect(mark(), mark_color_);
    if (layout_.kind != Kind::Tall && lock_in_mark()) return;
    const bool channel = mark_[0] == 'M';
    TextSize size = channel ? layout_.channel : layout_.letter;
    if (layout_.kind == Kind::Top) {
        size = channel ? fitting_size(mark_, mark_width_ - 2, kChannelSizes, std::size(kChannelSizes))
                       : fitting_size(mark_, mark_width_ - 2, kLetterSizes, std::size(kLetterSizes));
    }
    painter.text(mark_, mark_x_ + mark_width_ / 2, layout_.mark_y, {size, color::kValue, Align::Center});
}

void Field::draw(Painter &painter) const {
    if (!radio_on_) {
        painter.text("RADIO OFF", kWidth / 2, (kTopPanelHeight + bottom_) / 2,
                     {TextSize::k40, color::kIdle, Align::Center});
        return;
    }
    draw_mark(painter);
    if (layout_.kind != Kind::Tall && locked_) {
        painter.symbol(Symbol::Lock, lock_x_, layout_.mark_y, SymbolSize::k24, color::kOn);
    }
    if (message_over_second()) {
        const FieldLine &line = message_line();
        painter.text(message_, line.at.x, line.at.y,
                     {message_letters_.size, kMessageStyle.color, line.align, message_letters_.weight});
        return;
    }
    if (!second_hidden()) {
        if (framed_) painter.frame(frame(), color::kTransmit, layout_.frame_line);
        painter.text(second_letter_, layout_.second_letter.x, layout_.second_letter.y,
                     {layout_.second_letter_size, second_letter_color_, Align::Center});
        painter.text(name_, layout_.name.at.x, layout_.name.at.y, {layout_.name_size, color::kIdle, layout_.name.align});
    }
    if (layout_.kind != Kind::Tall) return;
    const Point line = layout_.message.at;
    if (locked_ && message_[0] == 0) {
        painter.symbol(Symbol::Lock, line.x + kLockCenter, line.y, SymbolSize::k24, color::kOn);
        painter.text(kLockText, line.x + kLockTextX, line.y, kMessageStyle);
    }
    painter.text(message_, line.x, line.y, kMessageStyle);
}

}  // namespace ui
