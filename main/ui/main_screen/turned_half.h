// The value being turned, in the right half of the top panel beside the large meter. On receive it has the whole half:
// a track with figures. A value without a track only takes the place of the gains, so that the filter stays. A place in the
// filter is shown here only while a strip covers the lower part of the screen, where the large filter would open.
// On transmit the value has the upper line.
#pragma once

#include "main_screen/tick_row.h"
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
    lv_obj_t *lone_area_ = nullptr;
    TextPart lone_label_, lone_value_;
};

}  // namespace ui
