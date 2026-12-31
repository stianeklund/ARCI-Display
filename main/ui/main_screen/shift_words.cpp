#include "main_screen/shift_words.h"

#include <cstring>

#include "main_screen/layout.h"

namespace ui {
namespace {

using main_layout::kMargin;

constexpr float kAfterWord = 10;
constexpr float kRitX = kMargin + 126;
constexpr float kXitX = kRitX + 52;
constexpr float kSplitTouch = 124, kTouch = 52;  // Widths
constexpr float kTouchBefore = 10, kTouchHeight = main_layout::kWordsTouchHeight;
constexpr TextSize kOffsetSizes[] = {TextSize::k24, TextSize::k22, TextSize::k20, TextSize::k18};

}  // namespace

void ShiftWords::create(lv_obj_t *parent, float y, float right, Callback<BottomKey> on_press, float touch_above) {
    y_ = y;
    const float left = kMargin - kTouchBefore, top = y - touch_above;
    create_part(parent, {left, top, right - left, kTouchHeight});
    const auto word = [&](LampWord &lamp, const char *text, float x, float width, BottomKey key) {
        lamp.create(obj(), text, {.x = x, .y = y, .bar_y = y + 16, .touch = {x - kTouchBefore, top, width, kTouchHeight}}, key,
                    Weight::Bold, on_press);
    };
    word(split_, "SPLIT", kMargin, kSplitTouch, BottomKey::Split);
    word(rit_, "RIT", kRitX, kTouch, BottomKey::Rit);
    word(xit_, "XIT", kXitX, kTouch, BottomKey::Xit);
    split_end_ = kMargin + text_width("SPLIT", LampWord::kSize) + kAfterWord;
    rit_end_ = kRitX + text_width("RIT", LampWord::kSize) + kAfterWord;
    xit_end_ = kXitX + text_width("XIT", LampWord::kSize) + kAfterWord;
}

void ShiftWords::show(const ShiftValues &values, RadioState radio, bool touch) {
    BottomLooks looks = looks_of({.radio = radio, .shifts = values});
    for (BottomLook *look : {&looks.split, &looks.rit, &looks.xit}) look->touch &= touch;
    const bool rit = values.rit.value_or(false), xit = values.xit.value_or(false);
    if (const lv_color_t color = radio == RadioState::NoLink ? color::kOff : color::kValue; !lv_color_eq(color, offset_color_)) {
        offset_color_ = color;
        redraw();
    }

    show_offset(split_offset_, values.split.value_or(false) ? values.split_offset : "", split_end_, kRitX - 6 - split_end_);
    // With both on the offset belongs to both
    show_offset(offset_, rit || xit ? values.offset : "", xit ? xit_end_ : rit_end_, kWidth);
    xit_.move_to(kXitX + (rit && !xit ? text_width(values.offset, kOffsetSizes[0]) + 4 : 0));

    split_.show(looks.split);
    rit_.show(looks.rit);
    xit_.show(looks.xit);
}

void ShiftWords::show_offset(Offset &shown, const char *text, float x, float room) {
    char next_text[sizeof shown.text] = "";
    std::strncpy(next_text, text, sizeof next_text - 1);
    if (std::strcmp(next_text, shown.text) == 0 && x == shown.x) return;
    Offset next = {.x = x, .size = fitting_size(next_text, room, kOffsetSizes, std::size(kOffsetSizes))};
    std::memcpy(next.text, next_text, sizeof next.text);
    for (const Offset *one : {&shown, &next}) {
        if (one->text[0] != 0) redraw({one->x - 1, y_ - 11, text_width(one->text, one->size) + 2, 23});
    }
    shown = next;
}

void ShiftWords::draw(Painter &painter) const {
    for (const Offset *one : {&split_offset_, &offset_}) {
        painter.text(one->text, one->x, y_, {.size = one->size, .color = offset_color_});
    }
}

}  // namespace ui
