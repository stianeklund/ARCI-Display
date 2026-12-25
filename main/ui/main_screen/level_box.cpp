#include "main_screen/level_box.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
using top_layout::kRightEdge;
using top_layout::kRightWidth;
using top_layout::kRightX;

constexpr Rect kArea = {kRightX, top_layout::kLevelsY, kRightWidth, top_layout::kRuleY - 2 - top_layout::kLevelsY};
constexpr GainPair::Place kGainsPlace = {.x = kRightX, .width = kRightWidth, .af_y = 68, .rf_y = 109};
// A value with its track is about on the lines of the gains. Without a track it is halfway between them
constexpr float kValueY = kGainsPlace.af_y, kValueTrackY = 106, kLoneValueY = (kGainsPlace.af_y + kGainsPlace.rf_y) / 2;
constexpr TextSize kLabelSize = TextSize::k20, kValueSize = TextSize::k28;
constexpr GainTrack::Look kValueLook = {8, 26, 8, color::kOn};
}  // namespace

void LevelBox::create(lv_obj_t *parent) {
    gains_area_ = create_panel(parent, kArea, color::kPanel);
    gains_.create(gains_area_, kGainsPlace);

    turned_area_ = create_panel(parent, kArea, color::kPanel);
    label_.create(turned_area_, kRightX, kValueY, kRightWidth, {.size = kLabelSize, .color = color::kOn});
    value_.create(turned_area_, kRightEdge, kValueY, kRightWidth, {.size = kValueSize, .align = Align::Right});
    track_.create(turned_area_, kRightX + kValueLook.marker_width / 2, kValueTrackY, kRightWidth - kValueLook.marker_width, kValueLook);
    lv_obj_set_hidden(turned_area_, true);
}

void LevelBox::set(const GainPair::Values &gains, const TurnedValue *turned) {
    lv_obj_set_hidden(gains_area_, turned != nullptr);
    lv_obj_set_hidden(turned_area_, turned == nullptr);
    if (turned != nullptr) {
        const float room = kRightWidth - text_width(turned->text, kValueSize) - 10;
        label_.set(text_width(turned->label, kLabelSize) > room ? turned->short_label : turned->label);
        value_.set(turned->text);
        const bool lone = turned->track == TurnedValue::Track::None;
        label_.move_to(lone ? kLoneValueY : kValueY);
        value_.move_to(lone ? kLoneValueY : kValueY);
        lv_obj_set_hidden(track_.obj(), lone);
        track_.set(turned->fraction, turned->track == TurnedValue::Track::Offset ? GainTrack::Origin::Middle : GainTrack::Origin::Left);
    }
    gains_.set(gains);
}

}  // namespace ui
