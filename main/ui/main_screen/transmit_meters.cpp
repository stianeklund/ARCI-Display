#include "main_screen/transmit_meters.h"

#include <iterator>

#include "main_screen/meter_marks.h"
#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace top_layout;
using namespace meter_marks;

constexpr int kShortSegments = kSegments / 2;
constexpr float kLongNameWidth = half::kCompWidth;
constexpr float kShortBarWidth = half::kShortPitch * kShortSegments;

constexpr SegmentMeter::Name name(const char *text, float width = kMeterNameWidth) { return {text, width, kNameSize}; }
constexpr Rect whole(float y) { return {half::kRightX, y, half::kWidth, kMeterBarHeight}; }
// Two beside each other, at both ends of the half
constexpr Rect first(float y, float name_width) { return {half::kRightX, y, name_width + kShortBarWidth, kMeterBarHeight}; }
constexpr Rect second(float y, float name_width) {
    const float width = name_width + kShortBarWidth;
    return {kRightEdge - width, y, width, kMeterBarHeight};
}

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

void TransmitMeters::create(lv_obj_t *parent, bool below_frequency) {
    below_frequency_ = below_frequency;
    short_swr_.create(parent, name("SWR"), second(half::kMeterY, kMeterNameWidth), kShortSegments, kSwrBlue);
    short_swr_scale_.create(parent, kShortSwr, std::size(kShortSwr), kRightEdge - kShortBarWidth, half::kScaleY, kShortBarWidth,
                            fraction(kSwrBlue));
    lower_compression_.create(parent, name("COMP", kLongNameWidth), first(half::kMeterY, kLongNameWidth), kShortSegments, kCompressionBlue);
    if (below_frequency) {
        // Behind the longer name, so that ALC and COMP start their bars at the same place
        short_alc_.create(parent, name("ALC", kLongNameWidth), first(half::kMeterY, kLongNameWidth), kShortSegments, kAlcBlue);
        compression_.create(parent, name("COMP", kLongNameWidth), first(half::kMeterY - kMeterPitch, kLongNameWidth), kShortSegments,
                            kCompressionBlue);
        return;
    }
    alc_.create(parent, name("ALC"), whole(half::kUpperMeterY), kSegments, kAlcBlue);
    short_alc_.create(parent, name("ALC"), first(half::kUpperMeterY, kMeterNameWidth), kShortSegments, kAlcBlue);
    compression_.create(parent, name("COMP", kLongNameWidth), second(half::kUpperMeterY, kLongNameWidth), kShortSegments, kCompressionBlue);
    lower_alc_.create(parent, name("ALC"), first(half::kMeterY, kMeterNameWidth), kShortSegments, kAlcBlue);
    swr_.create(parent, name("SWR"), whole(half::kMeterY), kSegments, kSwrBlue);
    swr_scale_.create(parent, kSwr, std::size(kSwr), half::kRightX + kMeterNameWidth, half::kScaleY, half::kWidth - kMeterNameWidth,
                      fraction(kSwrBlue));
}

void TransmitMeters::set(Mode mode, const MeterBlock::Values &v) {
    const SegmentMeter::Values alc = {.fraction = v.alc}, compression = {.fraction = v.compression};
    const SegmentMeter::Values swr = {.fraction = v.swr, .warning = v.high_swr};
    const bool alc_below = mode == Mode::AlcBelowValue, compression_below = mode == Mode::CompressionBelowValue;
    if (below_frequency_) {
        const bool shown = mode != Mode::Hidden;
        show(short_alc_, shown && !compression_below && mode != Mode::SwrOnly, alc);
        show(compression_, mode == Mode::AlcAndCompression, compression);
        show(lower_compression_, compression_below, compression);
        show(short_swr_, shown, swr);
        lv_obj_set_hidden(short_swr_scale_.obj(), !shown);
        return;
    }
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
