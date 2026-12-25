// The top panel with three meters in one block. Everything keeps its place, and the filter is always in view.
#pragma once

#include "main_screen/filter_box.h"
#include "main_screen/level_box.h"
#include "main_screen/meter_block.h"
#include "main_screen/radio_mark.h"
#include "main_screen/top_panel_data.h"

namespace ui {

class ThreeMetersTop {
public:
    void create(lv_obj_t *parent, const Action &open_filter);
    void set(const TopPanelData &data);  // Not for a radio that is off

private:
    lv_obj_t *connected_ = nullptr;  // What needs the link
    MeterBlock meters_;
    FilterBox filter_;
    LevelBox levels_;
    RadioMark mark_;
    TextPart clock_;
};

}  // namespace ui
