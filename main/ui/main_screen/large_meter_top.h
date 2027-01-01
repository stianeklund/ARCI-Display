// The top panel with one large meter in the left half: S on receive, power on transmit.
// The right half shows the filter with a block beside it, the other meters on transmit, or the value being turned. With
// the frequency at the top of that half, it has one row for all of this.
#pragma once

#include "main_screen/beside_block.h"
#include "main_screen/field_takes.h"
#include "main_screen/filter_box.h"
#include "main_screen/large_meter_row.h"
#include "main_screen/macros_key.h"
#include "main_screen/meter_scale.h"
#include "main_screen/radio_mark.h"
#include "main_screen/top_panel_data.h"
#include "main_screen/transmit_meters.h"
#include "main_screen/turned_half.h"

namespace ui {

class LargeMeterTop {
public:
    void create(lv_obj_t *parent, const Action &open_filter, const Action &open_macros, bool frequency_at_top);
    void set(const TopPanelData &data);  // Not for a radio that is off
    void set_meters(const MeterBlock::Values &meters);
    void set_taken(const FieldTakes &taken) {
        if (frequency_at_top_) row_.set_taken(taken);
    }

private:
    void set_left(const TopPanelData &data);
    void set_right(const TopPanelData &data);

    RadioMark mark_;
    TextPart clock_, mute_;
    MacrosKey macros_;
    SegmentMeter signal_, power_;
    MeterScale signal_scale_, power_scale_;
    MeterUse use_ = MeterUse::Measuring;
    bool transmitting_ = false;

    lv_obj_t *right_ = nullptr;     // Needs the link
    lv_obj_t *listening_ = nullptr;  // The filter and the block beside it
    FilterBox filter_;
    BesideBlock beside_;
    TurnedHalf turned_;
    TransmitMeters transmit_;
    TransmitMeters::Mode transmit_mode_ = TransmitMeters::Mode::Hidden;

    bool frequency_at_top_ = false;
    LargeMeterRow row_;  // In place of all of the right half above
};

}  // namespace ui
