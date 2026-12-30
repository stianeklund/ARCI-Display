// A value being turned, on one line: its name and the value at the right end. For the places in the top panel that have
// no more than that.
#pragma once

#include "main_screen/turned_value.h"
#include "widgets/gain_track.h"
#include "widgets/text_part.h"

namespace ui {

namespace short_track {
inline constexpr GainTrack::Look kLook = {8, 28, 8, color::kOn};
inline constexpr float kGap = 16 + kLook.marker_width / 2;  // The marker stands half outside its track
// The track must not move with the digits of the value
inline constexpr const char *kWidestLevel = "60 WPM";
inline constexpr const char *kWidestOffset = "\xE2\x88\x92" "9999 Hz";  // U+2212

inline float whole_width(const char *text, TextSize size) { return static_cast<float>(-floor_px(-text_width(text, size))); }
}  // namespace short_track

class TurnedLine {
public:
    enum class Form : uint8_t {
        NameAtStart,  // The name at x
        WithTrack,    // The same, and a short track between them for a level or an offset
        NameByValue,  // The name right before the value: what is at x is not part of the line
    };

    // From x to right, y is the centre of the capitals
    void create(lv_obj_t *parent, float x, float right, float y, Form form);
    void set(const TurnedValue &turned);
    void show(bool shown) { lv_obj_set_hidden(area_, !shown); }

private:
    lv_obj_t *area_ = nullptr;
    TextPart label_, value_;
    GainTrack track_;
    float x_ = 0, right_ = 0;
    Form form_ = Form::NameAtStart;
};

}  // namespace ui
