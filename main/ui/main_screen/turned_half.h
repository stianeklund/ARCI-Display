// The value being turned, in the right half of the top panel beside the large meter. On receive it has the whole half:
// a track with figures. A value without a track takes only the line above the block beside the filter, so that the filter
// stays in view. A
// place in the filter is shown here only while a strip covers the place of the large filter, or when a knob must not open it.
// On transmit the value has the upper line.
#pragma once

#include "main_screen/tick_row.h"
#include "main_screen/turned_line.h"
#include "main_screen/turned_value.h"
#include "widgets/gain_track.h"
#include "widgets/text_part.h"

namespace ui {

class TurnedHalf {
public:
    void create(lv_obj_t *parent);
    void set(const TurnedValue *turned, bool transmit);  // turned may be nullptr

private:
    void set_short_track(const TurnedValue &turned, const char *label);

    lv_obj_t *area_ = nullptr;
    TextPart label_, value_;
    GainTrack track_, short_track_;
    TickRow ticks_;
    TurnedLine lone_;  // Without a track
};

}  // namespace ui
