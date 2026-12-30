// Where everything of the field stands: with two frequencies below each other, with both in one row above the received
// sound, or with both in the top panel above a higher one.
#pragma once

#include <cstdint>

#include "main_screen/main_screen_choices.h"
#include "theme/painter.h"
#include "widgets/frequency.h"

namespace ui {

// A line of text: its left or its right end and the centre of its capitals
struct FieldLine {
    Point at = {};
    float width = 0;
    Align align = Align::Left;
};

struct FieldLayout {
    enum class Kind : uint8_t {
        Tall,  // The message has a line of its own
        Row,   // It stands in place of the second frequency, and so does the name of a memory channel
        Top,   // As in the row, but in the top panel
    };

    Kind kind = Kind::Tall;
    DigitFont main_font = DigitFont::Main, second_font = DigitFont::Second;
    Point main = {}, second = {};  // Left and top of 88.888.888
    float leftmost = Frequency::kNoBound, second_leftmost = Frequency::kNoBound;
    // The square after the main frequency: where it rests, and the least room to the digits before it
    float mark_x = 0, mark_size = 0, mark_gap = 0, mark_y = 0;
    float mark_right = 0;  // Not 0: its right side stays here, and it gets smaller when the digits reach it
    TextSize letter = TextSize::k40, channel = TextSize::k24;  // In the square
    Point second_letter = {};  // Its middle
    float frame = 0, frame_line = 3;
    TextSize second_letter_size = TextSize::k28, name_size = TextSize::k40;
    FieldLine name = {}, message = {}, transmit_message = {};  // The line of the message has LOCK too, if it is its own
    bool second_on_transmit = true;
    float words_y = 0, words_right = 0, words_above = 0;
    Rect touch = {};         // Of the frequency
    Rect filter_touch = {};  // Only at the top: the sound below opens the filter choice too
};

// bottom: where the field ends
FieldLayout field_layout(KeyNamesShown names, Waterfall waterfall, MetersAtTop meters, float bottom);

}  // namespace ui
