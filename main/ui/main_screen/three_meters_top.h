// The top panel with three meters in one block. Everything keeps its place, and the filter is always in view. With the
// frequency at the top, the picture of the filter gives its place to it: the second frequency and a value being turned
// then take the place of the filter.
#pragma once

#include "main_screen/field_takes.h"
#include "main_screen/filter_box.h"
#include "main_screen/level_box.h"
#include "main_screen/meter_block.h"
#include "main_screen/radio_mark.h"
#include "main_screen/top_panel_data.h"
#include "main_screen/turned_line.h"

namespace ui {

class ThreeMetersTop {
public:
    void create(lv_obj_t *parent, const Action &open_filter, bool frequency_at_top);
    void set(const TopPanelData &data);  // Not for a radio that is off
    void set_meters(const MeterBlock::Values &meters) { meters_.set(mode_, meters); }
    void set_taken(const FieldTakes &taken);

private:
    void apply_row();  // Which of the filter and a turned value is in view

    lv_obj_t *connected_ = nullptr;  // What needs the link
    MeterBlock meters_;
    MeterBlock::Mode mode_ = MeterBlock::Mode::Receive;
    FilterBox filter_;
    LevelBox levels_;
    RadioMark mark_;
    TextPart clock_, mute_;

    // Only with the frequency at the top
    bool frequency_at_top_ = false;
    TurnedLine turned_line_;
    bool turned_ = false;
    FieldTakes taken_;
};

}  // namespace ui
