#include "main_screen/level_box.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
using top_layout::kRightEdge;
using top_layout::kRightWidth;
using top_layout::kRightX;

constexpr Rect kArea = {kRightX, 46, kRightWidth, 50};
constexpr GainPair::Place kGainsPlace = {.x = kRightX, .width = kRightWidth, .af_y = 59, .rf_y = 85, .marker_height = 18};
constexpr float kValueY = 60, kValueTrackY = 83;
constexpr GainTrack::Look kValueLook = {6, 20, 8, color::kOn};
}  // namespace

void LevelBox::create(lv_obj_t *parent) {
    gains_area_ = create_panel(parent, kArea, color::kPanel);
    gains_.create(gains_area_, kGainsPlace);

    turned_area_ = create_panel(parent, kArea, color::kPanel);
    label_.create(turned_area_, kRightX, kValueY, kRightWidth, {.size = TextSize::k18, .color = color::kOn});
    value_.create(turned_area_, kRightEdge, kValueY, kRightWidth, {.size = TextSize::k24, .align = Align::Right});
    track_.create(turned_area_, kRightX + kValueLook.marker_width / 2, kValueTrackY, kRightWidth - kValueLook.marker_width, kValueLook);
    lv_obj_set_hidden(turned_area_, true);
}

void LevelBox::set(const GainPair::Values &gains, const TurnedValue *turned) {
    lv_obj_set_hidden(gains_area_, turned != nullptr);
    lv_obj_set_hidden(turned_area_, turned == nullptr);
    if (turned != nullptr) {
        const float room = kRightWidth - text_width(turned->text, TextSize::k24) - 10;
        label_.set(text_width(turned->label, TextSize::k18) > room ? turned->short_label : turned->label);
        value_.set(turned->text);
        lv_obj_set_hidden(track_.obj(), turned->track == TurnedValue::Track::None);
        track_.set(turned->fraction, turned->track == TurnedValue::Track::Offset ? GainTrack::Origin::Middle : GainTrack::Origin::Left);
    }
    gains_.set(gains);
}

}  // namespace ui
