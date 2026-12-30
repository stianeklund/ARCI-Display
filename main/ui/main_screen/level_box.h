// Beside three meters, below the clock: the value that is being turned.
#pragma once

#include "main_screen/turned_value.h"
#include "widgets/gain_track.h"
#include "widgets/text_part.h"

namespace ui {

class LevelBox {
public:
    void create(lv_obj_t *parent);
    void set(const TurnedValue *turned);  // May be nullptr

private:
    lv_obj_t *turned_area_ = nullptr;
    TextPart label_, value_;
    GainTrack track_;
};

}  // namespace ui
