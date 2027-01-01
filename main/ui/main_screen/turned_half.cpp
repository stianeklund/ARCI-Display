#include "main_screen/turned_half.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace top_layout;
using main_layout::kFirstLineY;
using namespace short_track;

constexpr GainTrack::Look kWideLook = {10, 34, 8, color::kOn};
constexpr float kTrackX = half::kRightX + kWideLook.marker_width / 2, kTrackY = 68,
                kTrackWidth = half::kWidth - kWideLook.marker_width;
constexpr float kTicksY = half::kFootY - 8;
constexpr Rect kUpperArea = {half::kArea.x, 0, half::kArea.w, 46};  // On transmit the meters stay below it
constexpr TextSize kLabelSize = TextSize::k22, kValueSize = TextSize::k28;
}  // namespace

void TurnedHalf::create(lv_obj_t *parent) {
    area_ = create_panel(parent, half::kArea, color::kPanel);
    label_.create(area_, half::kRightX, kFirstLineY, half::kWidth, {.size = kLabelSize, .color = color::kOn});
    value_.create(area_, kRightEdge, kFirstLineY, half::kWidth / 2, {.size = kValueSize, .align = Align::Right});
    track_.create(area_, kTrackX, kTrackY, kTrackWidth, kWideLook);
    short_track_.create(area_, kTrackX, kFirstLineY, kTrackWidth, kLook);
    ticks_.create(area_, half::kRightX, kTicksY, half::kWidth, kTrackX, kTrackWidth);

    // Over the title of the block beside the filter, so that the filter stays in view
    lone_.create(parent, half::kBesideLineX + 3, kRightEdge, kFirstLineY, TurnedLine::Form::NameByValue);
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
    lone_.show(lone);
    if (lone) lone_.set(*turned);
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
    const float left = half::kRightX + whole_width(label, kLabelSize) + short_track::kGap;
    const float right = kRightEdge - whole_width(offset ? kWidestOffset : kWidestLevel, kValueSize) - short_track::kGap;
    short_track_.move_to(left, right - left);
    short_track_.set(turned.fraction, offset ? GainTrack::Origin::Middle : GainTrack::Origin::Left);
}

}  // namespace ui
