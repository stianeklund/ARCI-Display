// The right half of the top panel beside one large meter, when the frequency stands at its top: one row at its foot.
// On receive the filter, on transmit ALC and SWR with COMP above ALC, or a value being turned in place of the left one.
#pragma once

#include "main_screen/field_takes.h"
#include "main_screen/filter_box.h"
#include "main_screen/top_panel_data.h"
#include "main_screen/transmit_meters.h"
#include "main_screen/turned_line.h"

namespace ui {

class LargeMeterRow {
public:
    void create(lv_obj_t *parent, const Action &open_filter);
    void set(const TopPanelData &data);  // Not without a link
    void set_meters(const MeterBlock::Values &meters);
    void set_taken(const FieldTakes &taken);

private:
    TransmitMeters::Mode meters_mode() const;
    void apply();

    FilterBox filter_;
    TurnedLine full_line_, part_line_, transmit_line_;  // On receive the whole row, or beside the filter
    TransmitMeters meters_;

    // What is wanted, apart from what the field takes
    bool transmit_ = false, processor_ = false, turned_ = false, tracked_ = false;
    TurnedValue::Judge judge_ = TurnedValue::Judge::Swr;
    MeterBlock::Values values_;
    bool message_ = false;
};

}  // namespace ui
