#include "main_screen/turned_half.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace top_layout;
using main_layout::kFirstLineY;

constexpr float kTrackX = half::kRightX + 4, kTrackY = 56, kTrackWidth = half::kWidth - 8;
constexpr float kTicksY = 85;
constexpr Rect kUpperArea = {half::kArea.x, 0, half::kArea.w, 46};  // On transmit the meters stay below it
constexpr GainTrack::Look kLook = {6, 26, 8, color::kOn};
constexpr GainTrack::Look kShortLook = {6, 22, 8, color::kOn};
constexpr TextSize kLabelSize = TextSize::k20, kValueSize = TextSize::k24;
constexpr float kShortTrackGap = 16;
constexpr float kLevelRoom = 76;                              // The track must not move with the digits of the value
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
    filter_.create(area_, {half::kRightX, half::kShapeY, half::kWidth, half::kShapeHeight});
}

void TurnedHalf::set(const TurnedValue *turned, bool transmit, const FilterGraph::Values &filter) {
    using Track = TurnedValue::Track;
    if (turned != nullptr) {
        place(area_, transmit ? kUpperArea : half::kArea);
        lv_obj_update_layout(area_);  // While it is still hidden, else its old size is drawn again too
    }
    lv_obj_set_hidden(area_, turned == nullptr);
    if (turned == nullptr) return;
    const bool tracked = turned->track != Track::None;
    const char *label = transmit && turned->track == Track::Offset ? turned->short_label : turned->label;
    label_.set(label);
    value_.set(turned->text);
    lv_obj_set_hidden(track_.obj(), transmit || !tracked);
    lv_obj_set_hidden(ticks_.obj(), transmit || !tracked);
    lv_obj_set_hidden(short_track_.obj(), !transmit || !tracked);
    lv_obj_set_hidden(filter_.obj(), transmit || tracked);
    if (tracked && transmit) {
        set_short_track(*turned, label);
    } else if (tracked) {
        track_.set(turned->fraction, turned->track == Track::Offset ? GainTrack::Origin::Middle : GainTrack::Origin::Left);
        ticks_.set(turned->ticks);
    } else if (!transmit) {
        filter_.set(filter);
    }
}

void TurnedHalf::set_short_track(const TurnedValue &turned, const char *label) {
    const bool offset = turned.track == TurnedValue::Track::Offset;
    const float left = half::kRightX + whole_width(label, kLabelSize) + kShortTrackGap;
    const float right = kRightEdge - (offset ? whole_width(kWidestOffset, kValueSize) : kLevelRoom) - kShortTrackGap;
    short_track_.move_to(left, right - left);
    short_track_.set(turned.fraction, offset ? GainTrack::Origin::Middle : GainTrack::Origin::Left);
}

}  // namespace ui
