// The panel at the top of the main screen: meters, filter, radio state, clock, gains or the value being turned.
// The function words in its lower part are a part of their own, placed on top of it.
#pragma once

#include <variant>

#include "main_screen/gear_key.h"
#include "main_screen/large_meter_top.h"
#include "main_screen/three_meters_top.h"
#include "main_screen/top_panel_data.h"

namespace ui {

class TopPanel {
public:
    struct Actions {
        Action open_filter;
        Action open_settings;
        Action open_macros;
    };

    void create(lv_obj_t *parent, const Actions &actions);
    // Texts are copied. Equal data redraws nothing
    void set(const TopPanelData &data);

private:
    MetersAtTop arranged() const;
    void arrange(MetersAtTop meters);

    Action open_filter_, open_macros_;
    lv_obj_t *powered_ = nullptr;  // Everything that is only there while the radio is on
    lv_obj_t *values_ = nullptr;   // The arranged part of it
    lv_obj_t *turned_line_ = nullptr;
    std::variant<std::monostate, ThreeMetersTop, LargeMeterTop> arrangement_;  // Only the chosen one exists
    TextPart clock_when_off_;
    GearKey gear_;
};

}  // namespace ui
