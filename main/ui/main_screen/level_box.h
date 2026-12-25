// Lower part of the right-hand column: AF and RF gain, or the value that is being turned.
#pragma once

#include "widgets/gain_track.h"
#include "widgets/text_part.h"

namespace ui {

struct TurnedValue {
    enum class Track : uint8_t { None, Level, Offset };
    const char *label = "";
    const char *short_label = "";  // Used when the label and the value do not fit beside each other
    const char *text = "";
    Track track = Track::Level;
    float fraction = 0;  // 0 to 1 of its range
};

class LevelBox {
public:
    struct Gains {
        float af = 0, rf = 0;  // 0 to 1. Below 0: not known, without a marker
        bool muted = false;
    };

    void create(lv_obj_t *parent);
    void set(const Gains &gains, const TurnedValue *turned);  // turned may be nullptr

private:
    struct Gain {
        TextPart name;
        GainTrack track;
        void create(lv_obj_t *parent, const char *name, float y);
    };
    lv_obj_t *gains_ = nullptr;
    lv_obj_t *turned_ = nullptr;
    Gain af_, rf_;
    TextPart mute_;
    TextPart label_, value_;
    GainTrack track_;
};

}  // namespace ui
