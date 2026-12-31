#include "main_screen/meter_block.h"

#include <iterator>

#include "main_screen/meter_marks.h"
#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace top_layout;
using namespace meter_marks;

// ALC and COMP share a row: two equal bars, with two dots for each segment
constexpr int kHalfSegments = kSegments / 2;
// COMP is smaller than the other names: as large as they are it would leave thinner segments
constexpr TextSize kCompressionSize = TextSize::k20;
constexpr float kCompressionGap = 5, kCompressionNameWidth = 55;
constexpr float kHalfWidth = (kMeterBarWidth - kCompressionGap - kCompressionNameWidth) / 2;
constexpr float kCompressionX = kMeterBarX + kHalfWidth + kCompressionGap;

constexpr bool whole_pixels(float v) { return px(v) * 1000 == floor_px(v * kScale * 1000 + 0.5f); }
static_assert(whole_pixels(kMeterBarWidth / kSegments) && whole_pixels(kHalfWidth / kHalfSegments));


constexpr SegmentMeter::Name name(const char *text) { return {text, kMeterNameWidth, kNameSize}; }
constexpr Rect full_row(int row) { return {kMargin, kFirstMeterY + kMeterPitch * row, kMetersWidth, kMeterBarHeight}; }
}  // namespace

void MeterBlock::create(lv_obj_t *parent) {
    Rect short_alc = full_row(1), compression = full_row(1);
    short_alc.w = kMeterNameWidth + kHalfWidth;
    compression.x = kCompressionX;
    compression.w = kCompressionNameWidth + kHalfWidth;
    signal_.create(parent, name("S"), full_row(0), kSegments, kSignalBlue);
    power_.create(parent, name("PWR"), full_row(0), kSegments, kPowerBlue);
    alc_.create(parent, name("ALC"), full_row(1), kSegments, kAlcBlue);
    short_alc_.create(parent, name("ALC"), short_alc, kHalfSegments, kAlcBlue);
    compression_.create(parent, {"COMP", kCompressionNameWidth, kCompressionSize}, compression, kHalfSegments, kCompressionBlue);
    swr_.create(parent, name("SWR"), full_row(2), kSegments, kSwrBlue);

    signal_scale_.create(parent, kSignal, std::size(kSignal), kMeterBarX, kUpperFiguresY, kMeterBarWidth, fraction(kSignalBlue));
    power_scale_.create(parent, kPower, std::size(kPower), kMeterBarX, kUpperFiguresY, kMeterBarWidth, fraction(kPowerBlue));
    swr_scale_.create(parent, kSwr, std::size(kSwr), kMeterBarX, kLowerFiguresY, kMeterBarWidth, fraction(kSwrBlue));
}

void MeterBlock::set(Mode mode, const Values &v) {
    if (!has_mode_ || mode != mode_) {
        has_mode_ = true;
        mode_ = mode;
        const bool processor = mode == Mode::TransmitWithProcessor;
        const bool transmit = mode == Mode::Transmit || processor;
        const MeterUse signal_use = mode == Mode::NoLink ? MeterUse::NoLink : MeterUse::Measuring;
        const MeterUse transmit_use = transmit ? MeterUse::Measuring : mode == Mode::NoLink ? MeterUse::NoLink : MeterUse::Resting;
        lv_obj_set_hidden(signal_.obj(), transmit);
        lv_obj_set_hidden(signal_scale_.obj(), transmit);
        lv_obj_set_hidden(power_.obj(), !transmit);
        lv_obj_set_hidden(power_scale_.obj(), !transmit);
        lv_obj_set_hidden(alc_.obj(), processor);
        lv_obj_set_hidden(short_alc_.obj(), !processor);
        lv_obj_set_hidden(compression_.obj(), !processor);
        signal_scale_.set(signal_use);
        swr_scale_.set(transmit_use);
    }
    set_meters(v);
}

void MeterBlock::set_meters(const Values &v) {
    const bool processor = mode_ == Mode::TransmitWithProcessor;
    const bool transmit = mode_ == Mode::Transmit || processor;
    const MeterUse signal_use = mode_ == Mode::NoLink ? MeterUse::NoLink : MeterUse::Measuring;
    const MeterUse transmit_use = transmit ? MeterUse::Measuring : mode_ == Mode::NoLink ? MeterUse::NoLink : MeterUse::Resting;
    if (transmit) {
        power_.set({.fraction = v.power, .peak = v.power_peak});
    } else {
        signal_.set({.fraction = v.signal, .peak = v.signal_peak, .use = signal_use});
    }
    const SegmentMeter::Values alc = {.fraction = v.alc, .use = transmit_use};
    if (processor) {
        short_alc_.set(alc);
        compression_.set({.fraction = v.compression});
    } else {
        alc_.set(alc);
    }
    swr_.set({.fraction = v.swr, .use = transmit_use, .warning = v.high_swr});
}

}  // namespace ui
