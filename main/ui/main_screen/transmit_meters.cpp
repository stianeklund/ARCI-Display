#include "main_screen/transmit_meters.h"

#include <iterator>

#include "main_screen/meter_marks.h"
#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace top_layout;
using namespace meter_marks;

constexpr float kUpperY = 18;
constexpr float kPairGap = 14;
constexpr float kPairWidth = (half::kWidth - kPairGap) / 2;
constexpr float kSecondX = half::kRightX + kPairWidth + kPairGap;
constexpr float kNameWidth = half::kMeterNameWidth, kLongNameWidth = 55;  // As COMP needs

constexpr Rect whole(float y) { return {half::kRightX, y, half::kWidth, half::kMeterHeight}; }
constexpr Rect first(float y) { return {half::kRightX, y, kPairWidth, half::kMeterHeight}; }
constexpr Rect second(float y) { return {kSecondX, y, kPairWidth, half::kMeterHeight}; }

// A meter that is not shown gets its values when it is needed
void show(SegmentMeter &meter, bool shown, const SegmentMeter::Values &values) {
    lv_obj_set_hidden(meter.obj(), !shown);
    if (shown) meter.set(values);
}
}  // namespace

TransmitMeters::Mode TransmitMeters::beside(TurnedValue::Judge judge) {
    switch (judge) {
        case TurnedValue::Judge::Alc: return Mode::AlcBelowValue;
        case TurnedValue::Judge::Compression: return Mode::CompressionBelowValue;
        case TurnedValue::Judge::Swr: break;
    }
    return Mode::BelowValue;
}

void TransmitMeters::create(lv_obj_t *parent) {
    alc_.create(parent, "ALC", whole(kUpperY), kNameWidth, kAlcHot);
    short_alc_.create(parent, "ALC", first(kUpperY), kNameWidth, kAlcHot);
    compression_.create(parent, "COMP", second(kUpperY), kLongNameWidth, kCompressionHot);
    lower_alc_.create(parent, "ALC", first(half::kMeterY), kLongNameWidth, kAlcHot);
    lower_compression_.create(parent, "COMP", first(half::kMeterY), kLongNameWidth, kCompressionHot);
    swr_.create(parent, "SWR", whole(half::kMeterY), kNameWidth, kSwrHot);
    short_swr_.create(parent, "SWR", second(half::kMeterY), kNameWidth, kSwrHot);
    swr_scale_.create(parent, kSwr, std::size(kSwr), half::kRightX + kNameWidth, half::kScaleY, half::kWidth - kNameWidth, kSwrHot);
    short_swr_scale_.create(parent, kShortSwr, std::size(kShortSwr), kSecondX + kNameWidth, half::kScaleY, kPairWidth - kNameWidth,
                            kSwrHot);
}

void TransmitMeters::set(Mode mode, const MeterBlock::Values &v) {
    const SegmentMeter::Values alc = {.fraction = v.alc}, compression = {.fraction = v.compression};
    const SegmentMeter::Values swr = {.fraction = v.swr, .warning = v.high_swr};
    const bool alc_below = mode == Mode::AlcBelowValue, compression_below = mode == Mode::CompressionBelowValue;
    const bool short_swr = alc_below || compression_below;
    const bool long_swr = mode != Mode::Hidden && !short_swr;
    show(alc_, mode == Mode::Alc, alc);
    show(short_alc_, mode == Mode::AlcAndCompression, alc);
    show(compression_, mode == Mode::AlcAndCompression, compression);
    show(lower_alc_, alc_below, alc);
    show(lower_compression_, compression_below, compression);
    show(swr_, long_swr, swr);
    show(short_swr_, short_swr, swr);
    lv_obj_set_hidden(swr_scale_.obj(), !long_swr);
    lv_obj_set_hidden(short_swr_scale_.obj(), !short_swr);
}

}  // namespace ui
