#include "main_screen/turned_line.h"

namespace ui {
namespace {
using namespace short_track;

constexpr TextSize kLabelSize = TextSize::k20, kValueSize = TextSize::k28;
constexpr float kHalfHeight = 17;  // Of the larger of the two
constexpr float kSpace = 10;       // Between the name and the value
constexpr float kLeastTrack = 50;  // A name that leaves less is too long
}  // namespace

void TurnedLine::create(lv_obj_t *parent, float x, float right, float y, Form form) {
    x_ = x;
    right_ = right;
    form_ = form;
    area_ = create_panel(parent, {x - 2, y - kHalfHeight, right - x + 4, 2 * kHalfHeight}, color::kPanel);
    const Align align = form == Form::NameByValue ? Align::Right : Align::Left;
    label_.create(area_, x, y, right - x, {.size = kLabelSize, .color = color::kOn, .align = align});
    value_.create(area_, right, y, right - x, {.size = kValueSize, .align = Align::Right});
    if (form == Form::WithTrack) track_.create(area_, x, y, right - x, kLook);
    show(false);
}

void TurnedLine::set(const TurnedValue &turned) {
    const bool offset = turned.track == TurnedValue::Track::Offset;
    const bool tracked = form_ == Form::WithTrack && turned.track != TurnedValue::Track::None;
    const float value = whole_width(tracked ? (offset ? kWidestOffset : kWidestLevel) : turned.text, kValueSize);
    const float room = right_ - x_ - value - (tracked ? 2 * kGap + kLeastTrack : kSpace);
    const char *label = whole_width(turned.label, kLabelSize) > room ? turned.short_label : turned.label;
    label_.set(label);
    value_.set(turned.text);
    if (form_ == Form::NameByValue) label_.move_across(right_ - value - kSpace);
    if (form_ != Form::WithTrack) return;
    lv_obj_set_hidden(track_.obj(), !tracked);
    if (!tracked) return;
    const float left = x_ + whole_width(label, kLabelSize) + kGap;
    track_.move_to(left, right_ - value - kGap - left);
    track_.set(turned.fraction, offset ? GainTrack::Origin::Middle : GainTrack::Origin::Left);
}

}  // namespace ui
