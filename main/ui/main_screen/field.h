// The black field in the middle of the main screen: the two frequencies, their VFO letters and the message line. SPLIT,
// RIT and XIT stand in it when the F-keys below have two lines of names. With the received sound shown below them, the
// frequencies are small and stand in one row. The sound itself is not drawn here.
#pragma once

#include <cstdint>

#include "main_screen/main_screen_choices.h"
#include "main_screen/radio_state.h"
#include "main_screen/shift_words.h"
#include "widgets/frequency.h"
#include "widgets/part.h"

namespace ui {

struct FieldData {
    RadioState radio = RadioState::Off;
    ShiftValues shifts = {};
    bool locked = false;
    bool strip_open = false;  // The frequency does not answer to touch then

    // The caller decides which VFO is the main one, and adds RIT or XIT
    uint32_t main_hz = 0;  // 0: not known yet
    uint32_t second_hz = 0;
    char main_vfo = 'A';
    char second_vfo = 'B';
    bool second_shown = true;

    int memory_channel = -1;      // -1: no memory channel. Else its name stands in place of the second frequency
    const char *memory_name = "";
    const char *typed = nullptr;  // A frequency being typed, may be empty. nullptr: main_hz is shown
};

class Field : public Part {
public:
    struct Actions {
        Action open_bands;
        Callback<BottomKey> shift_key;  // SPLIT, RIT or XIT
    };

    // names: what stands below the field decides its height. sound_below: the layout with one row
    void create(lv_obj_t *parent, KeyNamesShown names, const Actions &actions, bool sound_below = false);
    void show(const FieldData &data);
    // Stands in place of the LOCK sign, with one row in place of the second frequency, until it is empty. The text is copied
    void show_message(const char *message);

private:
    // Where everything stands
    struct Layout {
        bool row = false;  // Both frequencies in one row
        DigitFont main_font = DigitFont::Main;
        Point main = {}, second = {};  // Left and top of 88.888.888
        float leftmost = Frequency::kNoBound;  // Of the main frequency
        // The square after the main frequency: where it rests, and the least room to the digits before it
        float mark_x = 0, mark_size = 0, mark_gap = 0, mark_y = 0;
        TextSize letter = TextSize::k40, channel = TextSize::k24;  // In the square
        Point second_letter = {};  // Its middle
        float frame = 0;
        float name_right = 0, name_width = 0;
        Point line = {};  // Of the message and, not in the row, of LOCK
        float message_width = 0;
        float words_y = 0, words_right = 0, words_above = 0;
        Rect touch = {};  // Of the frequency
    };
    static Layout tall_layout(KeyNamesShown names, float bottom);
    static Layout row_layout(KeyNamesShown names);

    void show_mark(const FieldData &data);
    void show_second_letter(const FieldData &data, bool shown);
    void show_name(const char *name);
    void show_left_line(const char *text, bool locked);
    // Of the row
    void show_row_message(const char *text);
    void show_lock(bool locked);
    bool message_over_second() const { return layout_.row && message_[0] != 0; }
    bool lock_in_mark() const;
    void show_second_frequency();
    void draw(Painter &painter) const override;

    Rect mark() const;
    Rect frame() const;

    bool has_words_ = false;
    float bottom_ = 0;
    Layout layout_;
    ShiftWords words_;
    Frequency main_;
    Frequency second_;
    TouchArea touch_;

    // What is on the screen now
    bool radio_on_ = true;
    bool second_shown_ = true;
    char mark_[6] = {};
    lv_color_t mark_color_ = {};
    float mark_x_ = 0, mark_width_ = 0;
    float lock_x_ = 0;  // Of the symbol in the row
    char second_letter_[2] = {};
    lv_color_t second_letter_color_ = {};
    bool framed_ = false;
    bool locked_ = false;
    char name_[40] = {};
    char message_[64] = {};
};

}  // namespace ui
