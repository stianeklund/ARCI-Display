// The panel at the top of the main screen: meters, filter, radio state, clock, gains or the value being turned.
// The function words in its lower part are a part of their own, placed on top of it.
#pragma once

#include "main_screen/filter_box.h"
#include "main_screen/gear_key.h"
#include "main_screen/level_box.h"
#include "main_screen/meter_block.h"
#include "main_screen/radio_mark.h"
#include "main_screen/radio_state.h"

namespace ui {

struct TopPanelData {
    RadioState radio = RadioState::Off;
    bool processor = false;  // Adds the COMP meter on transmit
    MeterBlock::Values meters;
    const char *clock = "";
    FilterBox::Values filter;  // graph.dimmed is decided here
    LevelBox::Gains gains;
    const TurnedValue *turned = nullptr;  // The value for the hand, unless the large filter shows it
    bool large_filter_open = false;
    bool strip_open = false;  // A choice is open below: the panel does not react to touch
};

class TopPanel {
public:
    struct Actions {
        Action open_filter;
        Action open_settings;
    };

    void create(lv_obj_t *parent, const Actions &actions);
    // Texts are copied. Equal data redraws nothing
    void set(const TopPanelData &data);

private:
    lv_obj_t *panel_ = nullptr;
    lv_obj_t *powered_ = nullptr;    // Everything that is only there while the radio is on
    lv_obj_t *connected_ = nullptr;  // The part of it that needs the link
    lv_obj_t *turned_line_ = nullptr;
    MeterBlock meters_;
    FilterBox filter_;
    LevelBox levels_;
    RadioMark mark_;
    TextPart clock_, clock_when_off_;
    GearKey gear_;
};

}  // namespace ui
