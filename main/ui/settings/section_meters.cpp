#include "settings/section_meters.h"

#include <cstdio>

namespace ui {
namespace {

// The options stand in the order of the choices
constexpr const char *kMeters[] = {"1 LARGE", "3 SMALL"};
constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kWaterfall[] = {"OFF", "SMALL", "LARGE"};

// The setting is the time of one step, the text the time of all 30 from full scale to zero
void format_fall_time(int ms, char *out, size_t size) {
    std::snprintf(out, size, "%d.%d s", ms * 3 / 100, ms * 3 / 10 % 10);
}

constexpr const char *kMetersNotes[] = {"ALC and SWR only on transmit", "ALC and SWR always in view"};
constexpr const char *kWaterfallNotes[] = {"Large frequency", "Small frequency, sound below",
                                           "Frequency at the top"};
constexpr const char *kTxWaveNotes[] = {"Curve on transmit", "Your audio in the curve's place"};

// In the order of MeterRow
constexpr RowSpec kRows[kMeterRows] = {
    {.label = "Meter layout", .options = kMeters},
    {.label = "S-meter smoothing", .note = "Rises fast, falls slowly", .options = kOffOn, .first_is_off = true},
    {.label = "Peak hold", .note = "A mark at the highest S or power", .options = kOffOn, .first_is_off = true},
    {.label = "PEP peak", .note = "Peak mark on transmit, not the bar", .options = kOffOn, .first_is_off = true},
    {.label = "Peak decay", .note = "From full scale to zero", .type = RowType::Slide, .range = {10, 1000, 10},
     .format = format_fall_time},
    {.label = "Waterfall", .options = kWaterfall, .first_is_off = true},
    {.label = "TX waveform", .options = kOffOn, .first_is_off = true},
};

template <typename Choice, size_t kCount>
RowValue with_note(Choice choice, const char *const (&notes)[kCount]) {
    const int value = static_cast<int>(choice);
    return {.value = value, .note = notes[value]};
}

constexpr size_t kBeforeWaterfall = static_cast<size_t>(MeterRow::Waterfall);
constexpr size_t kBeforePeak = static_cast<size_t>(MeterRow::PeakHold);

}  // namespace

PageSpec meters_page(bool client) {
    if (client) return {kRows, {"METERS", "WATERFALL"}, kBeforeWaterfall};
    // One column beside an empty one looks unfinished, so the rows of the peak mark stand in the other
    return {std::span(kRows).first(kBeforeWaterfall), {"METERS", "PEAK"}, kBeforePeak};
}

std::array<RowValue, kMeterRows> meter_rows(const MeterValues &values) {
    const char *missing = values.peak_hold ? nullptr : "Needs Peak hold";
    // The waveform stands in the place of the curve above the waterfall. Its value is kept without that
    RowValue tx_wave = with_note(values.tx_wave, kTxWaveNotes);
    if (values.waterfall == Waterfall::Off) tx_wave = {.value = values.tx_wave, .note = "Needs Waterfall", .dead = true};
    return {{
        with_note(values.meters_at_top, kMetersNotes),
        {.value = values.smoothing},
        {.value = values.peak_hold},
        {.value = values.pep, .note = missing, .dead = !values.peak_hold},
        {.value = values.peak_fall_ms, .note = missing, .dead = !values.peak_hold},
        with_note(values.waterfall, kWaterfallNotes),
        tx_wave,
    }};
}

}  // namespace ui
