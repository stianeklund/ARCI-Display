// The receive filter on the main screen: the values of the radio with those of a finger on top, which of them is being
// changed, and whether the large picture of it is open. And the listening filter of the display (radio/listening_filter.h),
// which is what the pictures show while it is what is heard.
#pragma once

#include <optional>

#include "main_screen/large_filter_layout.h"
#include "radio/adjust_state.h"
#include "radio/filter_editor.h"
#include "radio/listening_filter.h"
#include "radio/touch_policy.h"
#include "radio/turned_filter.h"
#include "widgets/part.h"

// What the speaker has of the listening filter now, for the picture of the sound. Empty: no filter of the display
std::optional<radio::ListeningEdges> listening_edges();

class MainViewFilter {
public:
    // changed: something here has changed without a message of the radio
    void create(ui::Action changed);

    // Reads the radio. First in every update of the screen, so that all of its parts show the same values
    void update(std::optional<radio::Touch> strip);
    void on_turned_value();  // Of the console
    void forget();           // The one being changed: what was turned before has nothing to do with what is open now

    // As LargeFilter::Actions. Only when the filter may be changed now
    void hold(ui::FilterHandle handle);
    void pull(float distance, float per_hz);
    void step_notch(int steps);
    void release();

    const radio::FilterReadings &readings() const { return editor_.shown(); }  // Of the radio
    radio::FilterView view() const;  // Of the filter that is heard: the listening filter, or the one of the radio
    bool listening() const;          // view() is of the listening filter

    bool toggle_listening();     // The key LISTEN. False: not now
    bool knob_listens() const;   // The SHIFT/WIDTH knob of ARCI is for the listening filter
    void turn_width(int clicks);             // The knob, only then
    void turn_shift(int clicks, int speed);
    void reset_listening();                  // Held: the usual filter of the mode
    std::optional<radio::FilterControl> active() const;  // What is being changed, or was a moment ago
    bool large() const { return form_ != ui::LargeFilterData::Form::Closed; }
    bool covers_rows() const { return form_ == ui::LargeFilterData::Form::Knob; }  // Without a strip
    ui::LargeFilterData large_filter() const;
    bool changing() const { return held_ || recent_.control() || !editor_.idle(); }

private:
    void read_radio();
    void tick_listening(const radio::FilterReadings &readings);
    void turned(radio::FilterControl control);
    bool waits() const;  // Something waits for time to pass
    void tick();
    void touched(radio::FilterControl control);
    ui::LargeFilterData::Form form_for(std::optional<radio::Touch> strip) const;

    radio::FilterEditor editor_;
    radio::TurnedFilter recent_;
    std::optional<radio::Adjustment> console_;  // The last notch or shift the console announced
    std::optional<radio::FilterControl> held_;  // By a finger
    bool held_listening_ = false;               // Of the listening filter, not of the radio's
    ui::LargeFilterData::Form form_ = ui::LargeFilterData::Form::Closed;
    ui::Action changed_;
    lv_timer_t *timer_ = nullptr;  // Paused while nothing waits
};
