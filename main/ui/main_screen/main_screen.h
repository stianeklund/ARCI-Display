// The main screen: its five parts, the strip and the large filter on one LVGL screen. Data goes in, touches come out.
// It knows nothing about the radio.
#pragma once

#include <optional>
#include <variant>

#include "main_screen/bottom_line.h"
#include "main_screen/bottom_row.h"
#include "main_screen/field.h"
#include "main_screen/function_row.h"
#include "main_screen/key_names.h"
#include "main_screen/large_filter.h"
#include "main_screen/sound_strip.h"
#include "main_screen/strip.h"
#include "main_screen/top_panel.h"

namespace ui {

class MainScreen {
public:
    struct Actions {
        Callback<FunctionKey> function_key;
        Callback<BottomKey> bottom_key;
        Action open_filter;
        Action open_settings;
        Action open_bands;
        Action open_macros;
        Action open_waterfall;  // The strip of the received sound, by a hold on it
        Callback<int> choose;  // An option of the strip
        Action close_strip;
        LargeFilter::Actions large_filter;  // Without ignore_touch
    };

    MainScreen() = default;
    ~MainScreen();
    MainScreen(const MainScreen &) = delete;
    MainScreen &operator=(const MainScreen &) = delete;

    // Returns the LVGL screen, which is not shown yet. It looks as with the radio off until each part has its data
    lv_obj_t *create(const Actions &actions);

    // Another choice makes the field and what is below it new. They need their data again then, and with
    // Waterfall::Large or without it now the top panel too
    // waterfall: the field keeps room for the received sound, see main_layout::sound_area
    // meters: how the top panel is arranged, which the field with Waterfall::Large has to know
    // deck: of the settings below the sound, see has_bottom_line
    void arrange(KeyNamesShown names, Waterfall waterfall = Waterfall::Off, MetersAtTop meters = MetersAtTop::Three,
                 DeckSize deck = DeckSize::Slim);

    // Texts are copied. Equal data redraws nothing. Every part needs the same RadioState
    void show_top(const TopPanelData &data);
    void show_meters(const MeterBlock::Values &meters) { top_.set_meters(meters); }
    void show_field(const FieldData &data);
    void show_functions(const FunctionRowValues &values) { functions_.show(values); }
    void show_bottom(const BottomValues &values);
    void show_key_names(const KeyNamesValues &values) { if (names_at_bottom(names_)) lower_->key_names.show(values); }
    void show_strip(const StripData &data) { strip_.show(data); }  // The others need the same strip_open
    void show_sound_strip(const SoundStripData &data) { sound_strip_.show(data); }  // After the strip it lies in
    void ignore_strip_touch() { strip_.ignore_touch(); }
    void show_large_filter(const LargeFilterData &data) { large_filter_.show(data); }  // After the strip it lies in
    const LargeFilter &large_filter() const { return large_filter_; }

    // A few words in the field for 1.4 s: LOCKED, ON AIR, NO ARCI
    void show_message(const char *text);

private:
    // All below the top panel. The names of the F-keys decide how it is arranged
    struct Lower {
        Field field;
        std::variant<std::monostate, BottomRow, BottomLine> bottom;
        KeyNames key_names;
    };
    void make_lower();
    // With the frequency in the top panel the field and the panel give way to each other
    void share_top();

    lv_obj_t *screen_ = nullptr;
    lv_obj_t *lower_area_ = nullptr;
    lv_obj_t *field_area_ = nullptr;  // For the field that reaches into the top panel
    KeyNamesShown names_ = KeyNamesShown::Press;
    Waterfall waterfall_ = Waterfall::Off;
    MetersAtTop meters_ = MetersAtTop::Three;
    DeckSize deck_ = DeckSize::Slim;
    bool value_shown_ = false;  // A turned value in the top panel
    std::optional<Lower> lower_;
    Actions actions_;
    lv_timer_t *message_end_ = nullptr;  // Paused while there is no message
    TopPanel top_;
    FunctionRow functions_;
    Strip strip_;
    SoundStrip sound_strip_;  // Inside the strip
    LargeFilter large_filter_;
};

}  // namespace ui
