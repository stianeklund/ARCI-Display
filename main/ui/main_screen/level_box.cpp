#include "main_screen/level_box.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
using top_layout::kRightEdge;
using top_layout::kRightWidth;
using top_layout::kRightX;

constexpr Rect kArea = {kRightX, 46, kRightWidth, 50};
constexpr float kAfY = 59, kRfY = 85, kNameWidth = 32;
constexpr float kValueY = 60, kValueTrackY = 83;
constexpr GainTrack::Look kGainLook = {4, 18, 6, color::kValue};
constexpr GainTrack::Look kValueLook = {6, 20, 8, color::kOn};
}  // namespace

void LevelBox::Gain::create(lv_obj_t *parent, const char *text, float y) {
    name.create(parent, kRightX, y, kNameWidth - 6, {.size = TextSize::k18, .color = color::kIdle}, text);
    track.create(parent, kRightX + kNameWidth, y, kRightWidth - kNameWidth - kGainLook.marker_width / 2, kGainLook);
}

void LevelBox::create(lv_obj_t *parent) {
    gains_ = create_panel(parent, kArea, color::kPanel);
    af_.create(gains_, "AF", kAfY);
    rf_.create(gains_, "RF", kRfY);
    mute_.create(gains_, kRightEdge, kAfY, 60, {.size = TextSize::k18, .color = color::kOn, .align = Align::Right}, "MUTE");
    lv_obj_set_hidden(mute_.obj(), true);

    turned_ = create_panel(parent, kArea, color::kPanel);
    label_.create(turned_, kRightX, kValueY, kRightWidth, {.size = TextSize::k18, .color = color::kOn});
    value_.create(turned_, kRightEdge, kValueY, kRightWidth, {.size = TextSize::k24, .align = Align::Right});
    track_.create(turned_, kRightX + kValueLook.marker_width / 2, kValueTrackY, kRightWidth - kValueLook.marker_width, kValueLook);
    lv_obj_set_hidden(turned_, true);
}

void LevelBox::set(const Gains &gains, const TurnedValue *turned) {
    lv_obj_set_hidden(gains_, turned != nullptr);
    lv_obj_set_hidden(turned_, turned == nullptr);
    if (turned != nullptr) {
        const float room = kRightWidth - text_width(turned->text, TextSize::k24) - 10;
        label_.set(text_width(turned->label, TextSize::k18) > room ? turned->short_label : turned->label);
        value_.set(turned->text);
        lv_obj_set_hidden(track_.obj(), turned->track == TurnedValue::Track::None);
        track_.set(turned->fraction, turned->track == TurnedValue::Track::Offset ? GainTrack::Origin::Middle : GainTrack::Origin::Left);
    }
    af_.track.set(gains.af);
    rf_.track.set(gains.rf);
    lv_obj_set_hidden(af_.track.obj(), gains.muted || gains.af < 0);
    lv_obj_set_hidden(rf_.track.obj(), gains.rf < 0);
    lv_obj_set_hidden(mute_.obj(), !gains.muted);
}

}  // namespace ui
