// Beside three meters, the lower part of the right-hand column: AF and RF gain, or the value that is being turned.
#pragma once

#include "main_screen/gain_pair.h"
#include "main_screen/turned_value.h"

namespace ui {

class LevelBox {
public:
    void create(lv_obj_t *parent);
    void set(const GainPair::Values &gains, const TurnedValue *turned);  // turned may be nullptr

private:
    lv_obj_t *gains_area_ = nullptr;
    lv_obj_t *turned_area_ = nullptr;
    GainPair gains_;
    TextPart label_, value_;
    GainTrack track_;
};

}  // namespace ui
