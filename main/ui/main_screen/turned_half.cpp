#include "main_screen/turned_half.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace top_layout;
using main_layout::kFirstLineY;

constexpr GainTrack::Look kLook = {10, 34, 8, color::kOn};
constexpr GainTrack::Look kShortLook = {8, 28, 8, color::kOn};
constexpr float kTrackX = half::kRightX + kLook.marker_width / 2, kTrackY = 68, kTrackWidth = half::kWidth - kLook.marker_width;
constexpr float kTicksY = half::kFootY - 8;
constexpr Rect kUpperArea = {half::kArea.x, 0, half::kArea.w, 46};  // On transmit the meters stay below it
constexpr TextSize kLabelSize = TextSize::k22, kValueSize = TextSize::k28;
constexpr float kLoneLabelY = 42, kLoneValueY = 80;  // In place of the gains
constexpr float kShortTrackGap = 16 + kShortLook.marker_width / 2;  // The marker stands half outside its track
// The track must not move with the digits of the value
constexpr const char *kWidestLevel = "60 WPM";
constexpr const char *kWidestOffset = "\xE2\x88\x92" "9999 Hz";  // U+2212

float whole_width(const char *text, TextSize size) { return static_cast<float>(-floor_px(-text_width(text, size))); }
}  // namespace

void TurnedHalf::create(lv_obj_t *parent) {
    area_ = create_panel(parent, half::kArea, color::kPanel);
    label_.create(area_, half::kRightX, kFirstLineY, half::kWidth, {.size = kLabelSize, .color = color::kOn});
    value_.create(area_, kRightEdge, kFirstLineY, half::kWidth / 2, {.size = kValueSize, .align = Align::Right});
    track_.create(area_, kTrackX, kTrackY, kTrackWidth, kLook);
    short_track_.create(area_, kTrackX, kFirstLineY, kTrackWidth, kShortLook);
    ticks_.create(area_, half::kRightX, kTicksY, half::kWidth, kTrackX, kTrackWidth);

    lone_area_ = create_panel(parent, half::kGainsArea, color::kPanel);
    lone_label_.create(lone_area_, half::kGainsX, kLoneLabelY, kRightEdge - half::kGainsX, {.size = kLabelSize, .color = color::kOn});
    lone_value_.create(lone_area_, half::kGainsX, kLoneValueY, kRightEdge - half::kGainsX, {.size = kValueSize});
}

void TurnedHalf::set(const TurnedValue *turned, bool transmit) {
    using Track = TurnedValue::Track;
    const bool tracked = turned != nullptr && turned->track != Track::None;
    const bool lone = turned != nullptr && !tracked && !transmit, wide = turned != nullptr && !lone;
    if (wide) {
        place(area_, transmit ? kUpperArea : half::kArea);
        lv_obj_update_layout(area_);  // While it is still hidden, else its old size is drawn again too
    }
    lv_obj_set_hidden(area_, !wide);
    lv_obj_set_hidden(lone_area_, !lone);
    if (lone) {
        lone_label_.set(turned->label);
        lone_value_.set(turned->text);
    }
    if (!wide) return;
    const char *label = transmit && turned->track == Track::Offset ? turned->short_label : turned->label;
    label_.set(label);
    value_.set(turned->text);
    lv_obj_set_hidden(track_.obj(), transmit);
    lv_obj_set_hidden(ticks_.obj(), transmit);
    lv_obj_set_hidden(short_track_.obj(), !transmit || !tracked);
    if (tracked && transmit) {
        set_short_track(*turned, label);
    } else if (tracked) {
        track_.set(turned->fraction, turned->track == Track::Offset ? GainTrack::Origin::Middle : GainTrack::Origin::Left);
        ticks_.set(turned->ticks);
    }
}

void TurnedHalf::set_short_track(const TurnedValue &turned, const char *label) {
    const bool offset = turned.track == TurnedValue::Track::Offset;
    const float left = half::kRightX + whole_width(label, kLabelSize) + kShortTrackGap;
    const float right = kRightEdge - whole_width(offset ? kWidestOffset : kWidestLevel, kValueSize) - kShortTrackGap;
    short_track_.move_to(left, right - left);
    short_track_.set(turned.fraction, offset ? GainTrack::Origin::Middle : GainTrack::Origin::Left);
}

}  // namespace ui
