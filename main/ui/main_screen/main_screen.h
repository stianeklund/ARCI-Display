// The main screen: its five parts, the strip and the large filter on one LVGL screen. Data goes in, touches come out.
// It knows nothing about the radio.
#pragma once

#include "main_screen/bottom_row.h"
#include "main_screen/field.h"
#include "main_screen/function_row.h"
#include "main_screen/key_names.h"
#include "main_screen/large_filter.h"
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

    // Texts are copied. Equal data redraws nothing. Every part needs the same RadioState
    void show_top(const TopPanelData &data) { top_.set(data); }
    void show_field(const FieldData &data) { field_.show(data); }
    void show_functions(const FunctionRowValues &values) { functions_.show(values); }
    void show_bottom(const BottomRowValues &values) { bottom_.show(values); }
    void show_key_names(const KeyNamesValues &values) { key_names_.show(values); }
    void show_strip(const StripData &data) { strip_.show(data); }  // The others need the same strip_open
    void ignore_strip_touch() { strip_.ignore_touch(); }
    void show_large_filter(const LargeFilterData &data) { large_filter_.show(data); }  // After the strip it lies in
    const LargeFilter &large_filter() const { return large_filter_; }

    // A few words in the field for 1.4 s: LOCKED, ON AIR, LINK LOST
    void show_message(const char *text);

private:
    lv_obj_t *screen_ = nullptr;
    lv_timer_t *message_end_ = nullptr;  // Paused while there is no message
    TopPanel top_;
    Field field_;
    FunctionRow functions_;
    BottomRow bottom_;
    KeyNames key_names_;
    Strip strip_;
    LargeFilter large_filter_;
};

}  // namespace ui
