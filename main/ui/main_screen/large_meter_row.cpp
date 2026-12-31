#include "main_screen/large_meter_row.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace top_layout;

constexpr float kUpperRowY = half::kRowY - kMeterPitch;  // Where COMP stands
}  // namespace

void LargeMeterRow::create(lv_obj_t *parent, const Action &open_filter) {
    filter_.create(parent, {.x = half::kRightX, .width = half::kRowFilterWidth, .line_y = half::kRowY});
    filter_.set_action(Trigger::Press, open_filter);
    using Form = TurnedLine::Form;
    full_line_.create(parent, half::kRightX, kRightEdge, half::kRowY, Form::WithTrack);
    part_line_.create(parent, half::kRowPartX, kRightEdge, half::kRowY, Form::NameByValue);
    transmit_line_.create(parent, half::kRightX, half::kRightX + half::kPairWidth, kUpperRowY, Form::NameAtStart);
    meters_.create(parent, true);
}

void LargeMeterRow::set(const TopPanelData &data) {
    transmit_ = data.radio == RadioState::Transmit;
    processor_ = data.processor;
    turned_ = data.turned != nullptr;
    tracked_ = turned_ && data.turned->track != TurnedValue::Track::None;
    judge_ = turned_ ? data.turned->judge : TurnedValue::Judge::Swr;
    lv_obj_set_clickable(filter_.obj(), !data.strip_open);
    filter_.set(data.filter);
    if (turned_ && transmit_) transmit_line_.set(*data.turned);
    if (turned_ && !transmit_) (tracked_ ? full_line_ : part_line_).set(*data.turned);
    values_ = data.meters;
    apply();
}

void LargeMeterRow::set_meters(const MeterBlock::Values &meters) {
    values_ = meters;
    if (transmit_) meters_.set(meters_mode(), values_);
}

void LargeMeterRow::set_taken(const FieldTakes &taken) {
    if (taken.message == message_) return;
    message_ = taken.message;
    apply();
}

TransmitMeters::Mode LargeMeterRow::meters_mode() const {
    using Mode = TransmitMeters::Mode;
    const bool turned = turned_ && !message_;
    return !transmit_  ? Mode::Hidden
           : message_  ? Mode::SwrOnly
           : turned    ? TransmitMeters::beside(judge_)
           : processor_ ? Mode::AlcAndCompression
                        : Mode::Alc;
}

// A message has the right of the row on receive and the left of it on transmit
void LargeMeterRow::apply() {
    const bool turned = turned_ && !message_;
    const bool full = !transmit_ && turned && tracked_;
    filter_.show(!transmit_ && !full);
    full_line_.show(full);
    part_line_.show(!transmit_ && turned && !tracked_);
    transmit_line_.show(transmit_ && turned);
    meters_.set(meters_mode(), values_);
}

}  // namespace ui
