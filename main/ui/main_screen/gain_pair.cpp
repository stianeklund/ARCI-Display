#include "main_screen/gain_pair.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
constexpr float kNameWidth = 32, kMarkerWidth = 6, kMarkerHeight = 22, kThickness = 6;
constexpr TextStyle kNameStyle = {.size = top_layout::kNameSize, .color = color::kIdle};
constexpr TextStyle kMuteStyle = {.size = top_layout::kNameSize, .color = color::kOn, .align = Align::Right};
}  // namespace

void GainPair::Gain::create(lv_obj_t *parent, const char *text, float y, const Place &place) {
    name.create(parent, place.x, y, kNameWidth - 6, kNameStyle, text);
    track.create(parent, place.x + kNameWidth, y, place.width - kNameWidth - kMarkerWidth / 2,
                 {kThickness, kMarkerHeight, kMarkerWidth, color::kValue});
}

void GainPair::create(lv_obj_t *parent, const Place &place) {
    af_.create(parent, "AF", place.af_y, place);
    rf_.create(parent, "RF", place.rf_y, place);
    mute_.create(parent, place.x + place.width, place.af_y, 60, kMuteStyle, "MUTE");
    lv_obj_set_hidden(mute_.obj(), true);
}

void GainPair::set(const Values &values) {
    af_.track.set(values.af);
    rf_.track.set(values.rf);
    lv_obj_set_hidden(af_.track.obj(), values.muted || values.af < 0);
    lv_obj_set_hidden(rf_.track.obj(), values.rf < 0);
    lv_obj_set_hidden(mute_.obj(), !values.muted);
}

}  // namespace ui
