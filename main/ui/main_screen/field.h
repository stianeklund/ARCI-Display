// The black field in the middle of the main screen: the two frequencies, their VFO letters and the message line. SPLIT,
// RIT and XIT stand in it when the F-keys below have two lines of names.
#pragma once

#include <cstdint>

#include "main_screen/main_screen_choices.h"
#include "main_screen/radio_state.h"
#include "main_screen/shift_words.h"
#include "theme/shape_mask.h"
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
    int step_digit = 1;           // The digit one step of the knob changes: 0 for 1 Hz, 1 for 10 Hz. -1: none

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

    // names: what stands below the field decides its height
    void create(lv_obj_t *parent, KeyNamesShown names, const Actions &actions);
    void show(const FieldData &data);
    // Stands in place of the LOCK sign until it is empty. The text is copied
    void show_message(const char *message);

private:
    void show_mark(const FieldData &data);
    void show_second_letter(const FieldData &data, bool shown);
    void show_name(const char *name);
    void show_left_line(const char *text, bool locked);
    void draw(Painter &painter) const override;

    float second_centre() const;
    Rect mark() const;
    Rect frame() const;

    bool has_words_ = false;
    float bottom_ = 0;
    float main_y_ = 0;  // Of the large digits
    float line_x_ = 0, line_y_ = 0;  // Of the message, or LOCK
    ShiftWords words_;
    Frequency main_;
    Frequency second_;
    TouchArea touch_;
    ShapeMask lock_;

    // What is on the screen now
    bool radio_on_ = true;
    char mark_[6] = {};
    lv_color_t mark_color_ = {};
    char second_letter_[2] = {};
    lv_color_t second_letter_color_ = {};
    bool framed_ = false;
    bool locked_ = false;
    char name_[40] = {};
    char message_[64] = {};
};

}  // namespace ui
