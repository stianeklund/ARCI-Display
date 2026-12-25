#include "main_screen/large_meter_top.h"

#include <iterator>

#include "main_screen/meter_marks.h"
#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace top_layout;
using main_layout::kFirstLineY;
using namespace meter_marks;

constexpr Rect kRow = {kMargin, half::kMeterY, half::kWidth, half::kMeterHeight};
constexpr float kBarX = kMargin + half::kMeterNameWidth, kBarWidth = half::kWidth - half::kMeterNameWidth;
constexpr float kClockX = kMargin + 66;
constexpr float kFilterPart = floor_px(half::kWidth * 0.48f + 0.5f);
constexpr float kGainsX = half::kRightX + kFilterPart + 28;
constexpr GainPair::Place kGainsPlace = {
    .x = kGainsX, .width = kRightEdge - kGainsX, .af_y = 36, .rf_y = 74, .marker_height = 20};
constexpr Rect kMiddleLine = {kWidth / 2, 14, 1, 76};
}  // namespace

void LargeMeterTop::create(lv_obj_t *parent, const Action &open_filter) {
    clock_.create(parent, kClockX, kFirstLineY, kClockWidth, {.size = TextSize::k24});
    mark_.create(parent, kMargin);
    signal_.create(parent, "S", kRow, half::kMeterNameWidth, kSignalHot);
    power_.create(parent, "PWR", kRow, half::kMeterNameWidth, kPowerHot);
    signal_scale_.create(parent, kSignal, std::size(kSignal), kBarX, half::kScaleY, kBarWidth, kSignalHot);
    power_scale_.create(parent, kPower, std::size(kPower), kBarX, half::kScaleY, kBarWidth, kPowerHot);

    right_ = create_panel(parent, half::kArea, color::kPanel);
    listening_ = create_panel(right_, half::kArea, color::kPanel);
    filter_.create(listening_, {.x = half::kRightX, .width = kFilterPart, .shape_y = half::kShapeY, .shape_height = half::kShapeHeight});
    filter_.set_action(Trigger::Press, open_filter);
    gains_.create(listening_, kGainsPlace);
    turned_.create(right_);
    transmit_.create(right_);
    create_panel(parent, kMiddleLine, color::kLine);
}

void LargeMeterTop::set(const TopPanelData &data) {
    set_left(data);
    const bool lost = data.radio == RadioState::NoLink;
    lv_obj_set_hidden(right_, lost);
    if (!lost) set_right(data);
}

void LargeMeterTop::set_left(const TopPanelData &data) {
    const bool lost = data.radio == RadioState::NoLink, transmit = data.radio == RadioState::Transmit;
    mark_.set(data.radio);
    lv_obj_set_hidden(clock_.obj(), lost);  // The mark needs its place
    clock_.set(data.clock);
    lv_obj_set_hidden(signal_.obj(), transmit);
    lv_obj_set_hidden(signal_scale_.obj(), transmit);
    lv_obj_set_hidden(power_.obj(), !transmit);
    lv_obj_set_hidden(power_scale_.obj(), !transmit);
    signal_.set({.fraction = data.meters.signal, .peak = data.meters.signal_peak, .dimmed = lost});
    signal_scale_.set_dimmed(lost);
    power_.set({.fraction = data.meters.power, .peak = data.meters.power_peak});
}

void LargeMeterTop::set_right(const TopPanelData &data) {
    const bool transmit = data.radio == RadioState::Transmit;
    const bool listening = !transmit && data.turned == nullptr;
    lv_obj_set_hidden(listening_, !listening);
    lv_obj_set_clickable(filter_.obj(), !data.strip_open);
    if (listening) {
        filter_.set(data.filter);
        gains_.set(data.gains);
    }
    turned_.set(data.turned, transmit, data.filter.graph);

    using Mode = TransmitMeters::Mode;
    transmit_.set(!transmit                ? Mode::Hidden
                  : data.turned != nullptr ? TransmitMeters::beside(data.turned->judge)
                  : data.processor         ? Mode::AlcAndCompression
                                           : Mode::Alc,
                  data.meters);
}

}  // namespace ui
