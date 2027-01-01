#include "main_screen/large_meter_top.h"

#include <iterator>

#include "main_screen/meter_marks.h"
#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace top_layout;
using main_layout::kFirstLineY;
using namespace meter_marks;

constexpr Rect kRow = {kMargin, half::kMeterY, half::kLeftWidth, kMeterBarHeight};  // The name is on the line of the figures
constexpr Rect kMiddleLine = {half::kMiddleX, half::kTopY, 1, half::kFootY - half::kTopY};
constexpr Rect kBesideLine = {half::kBesideLineX, half::kTopY, 1, half::kFootY - half::kTopY};
// The filter is beside the S meter, with its figures on the line of those of the meter
static_assert(half::kMeterY - half::kScaleY == FilterGraph::kFigureRise);
}  // namespace

void LargeMeterTop::create(lv_obj_t *parent, const Action &open_filter, const Action &open_macros, bool frequency_at_top) {
    frequency_at_top_ = frequency_at_top;
    clock_.create(parent, half::kClockX, kFirstLineY, kClockWidth, {.size = kClockSize, .weight = kClockWeight});
    mark_.create(parent, kMargin);
    mute_.create(parent, half::kGearX - kMuteBeforeGear, kFirstLineY, kMuteWidth, kMuteStyle, "MUTE");
    macros_.create(parent, half::kMacrosRight);
    macros_.set_action(Trigger::Press, open_macros);
    signal_.create(parent, {}, kRow, kSegments, kSignalBlue);
    power_.create(parent, {}, kRow, kSegments, kPowerBlue);
    signal_scale_.create(parent, kNamedSignal, std::size(kNamedSignal), kMargin, half::kScaleY, half::kLeftWidth, fraction(kSignalBlue));
    power_scale_.create(parent, kNamedPower, std::size(kNamedPower), kMargin, half::kScaleY, half::kLeftWidth, fraction(kPowerBlue));

    right_ = create_panel(parent, half::kArea, color::kPanel);
    create_panel(parent, kMiddleLine, color::kLine);
    if (frequency_at_top) {
        row_.create(right_, open_filter);
        return;
    }
    listening_ = create_panel(right_, half::kArea, color::kPanel);
    filter_.create(listening_, {.x = half::kRightX, .width = half::kBesideFilterWidth, .shape_y = half::kMeterY,
                                .shape_height = kMeterBarHeight});
    filter_.set_action(Trigger::Press, open_filter);
    create_panel(listening_, kBesideLine, color::kLine);
    beside_.create(listening_);
    turned_.create(right_);
    transmit_.create(right_);
}

void LargeMeterTop::set(const TopPanelData &data) {
    set_left(data);
    const bool lost = data.radio == RadioState::NoLink;
    lv_obj_set_hidden(right_, lost);
    if (!lost) set_right(data);
    set_meters(data.meters);
}

void LargeMeterTop::set_meters(const MeterBlock::Values &meters) {
    if (transmitting_) {
        power_.set({.fraction = meters.power, .peak = meters.power_peak});
    } else {
        signal_.set({.fraction = meters.signal, .peak = meters.signal_peak, .use = use_});
    }
    if (lv_obj_is_hidden(right_)) return;
    if (frequency_at_top_) {
        row_.set_meters(meters);
    } else if (transmit_mode_ != TransmitMeters::Mode::Hidden) {
        transmit_.set(transmit_mode_, meters);
    }
}

void LargeMeterTop::set_left(const TopPanelData &data) {
    const bool lost = data.radio == RadioState::NoLink, transmit = data.radio == RadioState::Transmit;
    transmitting_ = transmit;
    use_ = lost ? MeterUse::NoLink : MeterUse::Measuring;
    mark_.set(data.radio, data.remote_lost);
    lv_obj_set_hidden(clock_.obj(), lost);  // The mark needs its place
    clock_.set(data.clock);
    lv_obj_set_hidden(mute_.obj(), lost || !data.muted);
    // F-KEYS has the place before the gear
    mute_.move_across(data.macros_key ? half::kMacrosRight : half::kGearX - kMuteBeforeGear);
    mute_.move_to(data.macros_key ? kMuteY : kFirstLineY);
    lv_obj_set_hidden(macros_.obj(), !data.macros_key);
    macros_.show(data.radio == RadioState::Receive, !lost && !data.strip_open);
    lv_obj_set_hidden(signal_.obj(), transmit);
    lv_obj_set_hidden(signal_scale_.obj(), transmit);
    lv_obj_set_hidden(power_.obj(), !transmit);
    lv_obj_set_hidden(power_scale_.obj(), !transmit);
    signal_scale_.set(use_);
}

void LargeMeterTop::set_right(const TopPanelData &data) {
    if (frequency_at_top_) {
        row_.set(data);
        return;
    }
    const bool transmit = data.radio == RadioState::Transmit;
    // Beside a value without a track, such as a place in the filter, the filter stays
    const bool listening = !transmit && (data.turned == nullptr || data.turned->track == TurnedValue::Track::None);
    lv_obj_set_hidden(listening_, !listening);
    lv_obj_set_clickable(filter_.obj(), !data.strip_open);
    if (listening) filter_.set(data.filter);
    beside_.set(data.beside);  // Also while it is hidden: nothing is drawn then
    turned_.set(data.turned, transmit);

    using Mode = TransmitMeters::Mode;
    transmit_mode_ = !transmit                ? Mode::Hidden
                     : data.turned != nullptr ? TransmitMeters::beside(data.turned->judge)
                     : data.processor         ? Mode::AlcAndCompression
                                              : Mode::Alc;
    if (transmit_mode_ == Mode::Hidden) transmit_.set(Mode::Hidden, data.meters);
}

}  // namespace ui
