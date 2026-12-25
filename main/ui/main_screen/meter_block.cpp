#include "main_screen/meter_block.h"

#include <iterator>

#include "main_screen/meter_marks.h"
#include "main_screen/top_layout.h"

namespace ui {
namespace {
using main_layout::kMargin;
using namespace meter_marks;

constexpr float kNameWidth = 42;
constexpr float kBarX = kMargin + kNameWidth;
constexpr float kBarWidth = top_layout::kMetersWidth - kNameWidth;
constexpr float kBarHeight = 14;
constexpr float kRowY[] = {27, 46, 65};
constexpr float kUpperScaleY = 16, kLowerScaleY = 90;
constexpr float kShortAlcWidth = floor_px(kBarWidth * 0.46f + 0.5f);
constexpr float kCompressionX = kBarX + kShortAlcWidth + 10;
constexpr float kCompressionNameWidth = 53;

constexpr Rect full_row(int row) { return {kMargin, kRowY[row], top_layout::kMetersWidth, kBarHeight}; }
}  // namespace

void MeterBlock::create(lv_obj_t *parent) {
    signal_.create(parent, "S", full_row(0), kNameWidth, kSignalHot);
    power_.create(parent, "PWR", full_row(0), kNameWidth, kPowerHot);
    alc_.create(parent, "ALC", full_row(1), kNameWidth, kAlcHot);
    short_alc_.create(parent, "ALC", {kMargin, kRowY[1], kNameWidth + kShortAlcWidth, kBarHeight}, kNameWidth, kAlcHot);
    compression_.create(parent, "COMP", {kCompressionX, kRowY[1], kBarX + kBarWidth - kCompressionX, kBarHeight},
                        kCompressionNameWidth, kCompressionHot);
    swr_.create(parent, "SWR", full_row(2), kNameWidth, kSwrHot);
    signal_scale_.create(parent, kSignal, std::size(kSignal), kBarX, kUpperScaleY, kBarWidth, kSignalHot);
    power_scale_.create(parent, kPower, std::size(kPower), kBarX, kUpperScaleY, kBarWidth, kPowerHot);
    swr_scale_.create(parent, kSwr, std::size(kSwr), kBarX, kLowerScaleY, kBarWidth, kSwrHot);
}

void MeterBlock::set(Mode mode, const Values &v) {
    const bool processor = mode == Mode::TransmitWithProcessor;
    const bool transmit = mode == Mode::Transmit || processor;
    const bool no_link = mode == Mode::NoLink;
    lv_obj_set_hidden(signal_.obj(), transmit);
    lv_obj_set_hidden(signal_scale_.obj(), transmit);
    lv_obj_set_hidden(power_.obj(), !transmit);
    lv_obj_set_hidden(power_scale_.obj(), !transmit);
    lv_obj_set_hidden(alc_.obj(), processor);
    lv_obj_set_hidden(short_alc_.obj(), !processor);
    lv_obj_set_hidden(compression_.obj(), !processor);

    const SegmentMeter::Values alc = {.fraction = v.alc, .dimmed = !transmit};
    signal_.set({.fraction = v.signal, .peak = v.signal_peak, .dimmed = no_link});
    power_.set({.fraction = v.power, .peak = v.power_peak});
    alc_.set(alc);
    short_alc_.set(alc);
    compression_.set({.fraction = v.compression});
    swr_.set({.fraction = v.swr, .dimmed = !transmit, .warning = v.high_swr});
    signal_scale_.set_dimmed(no_link);
    swr_scale_.set_dimmed(!transmit);
}

}  // namespace ui
