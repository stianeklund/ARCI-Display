// The black field in the middle of the main screen: the two frequencies, their VFO letters and the message line. SPLIT,
// RIT and XIT stand in it when the F-keys below have two lines of names, unless the frequency is in the top panel. With
// the received sound shown below them, the frequencies are small and stand in one row, or in the top panel. The sound
// itself is not drawn here.
#pragma once

#include <cstdint>

#include "main_screen/field_layout.h"
#include "main_screen/field_takes.h"
#include "main_screen/main_screen_choices.h"
#include "main_screen/radio_state.h"
#include "main_screen/shift_words.h"
#include "widgets/frequency.h"
#include "widgets/hold_area.h"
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
        Action open_filter = {};       // Only with the frequency at the top, where the second one can hide FILTER
        Action open_sound = {};        // A hold on the received sound
        Callback<BottomKey> shift_key;  // SPLIT, RIT or XIT
    };

    // names, waterfall and deck: what stands below the field decides its height. meters: only for Waterfall::Large,
    // where the field draws in the top panel too: its parent must reach over it
    void create(lv_obj_t *parent, KeyNamesShown names, Waterfall waterfall, MetersAtTop meters, const Actions &actions,
                DeckSize deck = DeckSize::Slim);
    void show(const FieldData &data);
    // Stands in place of the LOCK sign, else in place of the second frequency, until it is empty. The text is copied
    void show_message(const char *message);

    // Only with the frequency at the top: what of it lies over the top panel, and a value turned there, which may
    // have the place of the second frequency
    FieldTakes takes() const;
    void set_value_shown(bool shown);

private:
    void show_mark(const FieldData &data);
    void show_second_letter(const FieldData &data, bool shown);
    void show_name(const char *name);
    void show_left_line(const char *text, bool locked);
    // In place of the second frequency
    void show_line_message(const char *text);
    void show_lock(bool locked);
    void set_transmit(bool transmit);
    void redraw_second_place();
    void redraw_line(const FieldLine &line, float width, TextSize size);
    bool message_over_second() const { return layout_.kind != FieldLayout::Kind::Tall && message_[0] != 0; }
    // Something of the top panel, or transmit, has the place of the second frequency
    bool second_hidden() const;
    bool lock_in_mark() const;
    void show_second_frequency();
    void draw(Painter &painter) const override;
    void draw_mark(Painter &painter) const;

    Rect mark() const;
    Rect frame() const;
    const FieldLine &message_line() const { return transmit_ ? layout_.transmit_message : layout_.message; }

    bool has_words_ = false;
    float bottom_ = 0;
    FieldLayout layout_;
    ShiftWords words_;
    Frequency main_;
    Frequency second_;
    TouchArea touch_;
    HoldArea sound_touch_;  // Only with the received sound below

    // What is on the screen now
    bool radio_on_ = true;
    bool transmit_ = false;
    bool value_shown_ = false;
    bool second_shown_ = true;
    char mark_[6] = {};
    lv_color_t mark_color_ = {};
    float mark_x_ = 0, mark_width_ = 0;
    float lock_x_ = 0;  // Of the symbol
    char second_letter_[2] = {};
    lv_color_t second_letter_color_ = {};
    bool framed_ = false;
    bool locked_ = false;
    char name_[40] = {};
    char message_[64] = {};
    Letters message_letters_ = {TextSize::k20, Weight::Wide};
};

}  // namespace ui
