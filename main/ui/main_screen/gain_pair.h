// AF and RF gain as two tracks below each other, or MUTE in place of the first.
#pragma once

#include "widgets/gain_track.h"
#include "widgets/text_part.h"

namespace ui {

class GainPair {
public:
    struct Values {
        float af = 0, rf = 0;  // 0 to 1. Below 0: not known, without a marker
        bool muted = false;
    };
    struct Place {
        float x, width;
        float af_y, rf_y;  // Centre of each line
        float marker_height;
    };

    void create(lv_obj_t *parent, const Place &place);
    void set(const Values &values);

private:
    struct Gain {
        TextPart name;
        GainTrack track;
        void create(lv_obj_t *parent, const char *name, float y, const Place &place);
    };
    Gain af_, rf_;
    TextPart mute_;
};

}  // namespace ui
