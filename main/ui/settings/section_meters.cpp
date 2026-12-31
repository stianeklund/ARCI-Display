#include "settings/section_meters.h"

#include <cstdio>

#include "main_screen/sound_strip.h"

namespace ui {
namespace {

// The options stand in the order of the choices
constexpr const char *kMeters[] = {"1 LARGE", "3 SMALL"};
constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kWaterfall[] = {"OFF", "SMALL", "LARGE"};
constexpr const char *kAveraging[] = {"OFF", "LOW", "MEDIUM", "HIGH"};  // In the order of SoundAveraging
constexpr const char *kFlatten[] = {"OFF", "AUTO", "ON"};              // In the order of kSoundFlattens
constexpr const char *kFlattenNotes[] = {"Levels received noise", "On in DATA modes", "Levels received noise"};
constexpr const char *kCleaning[] = {"OFF", "LOW", "HIGH"};             // In the order of SoundCleaning

void format_contrast(int value, char *out, size_t size) { std::snprintf(out, size, "%d", value); }

// The setting is the time of one step, the text the time of all 30 from full scale to zero
void format_fall_time(int ms, char *out, size_t size) {
    std::snprintf(out, size, "%d.%d s", ms * 3 / 100, ms * 3 / 10 % 10);
}

constexpr const char *kMetersNotes[] = {"ALC and SWR only on transmit", "ALC and SWR always in view"};
constexpr const char *kWaterfallNotes[] = {"Large frequency", "Small frequency, sound below",
                                           "Frequency at the top"};
constexpr const char *kTxWaveNotes[] = {"Curve on transmit", "Your audio in the curve's place"};
constexpr const char *kSpeed[] = {"RAPID", "FAST", "SLOW", "LONG"};  // In the order of kSoundSpeeds
constexpr const char *kSpeedNotes[] = {"About 60 rows a second", "About 30 rows a second", "Twice as far back",
                                       "Over a minute, for FT8"};

// In the order of MeterRow
constexpr RowSpec kRows[kMeterRows] = {
    {.label = "Meter layout", .options = kMeters},
    {.label = "S-meter smoothing", .note = "Rises fast, falls slowly", .options = kOffOn, .first_is_off = true},
    {.label = "Peak hold", .note = "A mark at the highest S or power", .options = kOffOn, .first_is_off = true},
    {.label = "PEP peak", .note = "Peak mark on transmit, not the bar", .options = kOffOn, .first_is_off = true},
    {.label = "Peak decay", .note = "From full scale to zero", .type = RowType::Slide, .range = {10, 1000, 10},
     .format = format_fall_time},
    {.label = "TX waveform", .options = kOffOn, .first_is_off = true},
    {.label = "Waterfall", .options = kWaterfall, .first_is_off = true},
    {.label = "Gain", .note = "Higher shows weaker sounds", .type = RowType::Step,
     .range = {-kSoundGainMost, kSoundGainMost, 1}, .format = format_sound_gain},
    {.label = "Contrast", .note = "Higher sets signals apart", .type = RowType::Step,
     .range = {0, kSoundContrastMost, 1}, .format = format_contrast},
    {.label = "Averaging", .note = "Calms the noise", .options = kAveraging, .first_is_off = true},
    {.label = "Flatten", .options = kFlatten, .first_is_off = true},
    {.label = "Noise cleaning", .note = "Darkens received noise", .options = kCleaning, .first_is_off = true},
    {.label = "Speed", .options = kSpeed},
};

template <typename Choice, size_t kCount>
RowValue with_note(Choice choice, const char *const (&notes)[kCount]) {
    const int value = static_cast<int>(choice);
    return {.value = value, .note = notes[value]};
}

constexpr size_t kBeforeSound = static_cast<size_t>(MeterRow::TxWave);
constexpr size_t kBeforeWaterfall = static_cast<size_t>(MeterRow::Waterfall);
constexpr size_t kBeforePeak = static_cast<size_t>(MeterRow::PeakHold);

}  // namespace

PageSpec meters_page(bool client) {
    if (client) return {kRows, {"METERS", "WATERFALL"}, kBeforeWaterfall};
    // One column beside an empty one looks unfinished, so the rows of the peak mark stand in the other
    return {std::span(kRows).first(kBeforeSound), {"METERS", "PEAK"}, kBeforePeak};
}

std::array<RowValue, kMeterRows> meter_rows(const MeterValues &values) {
    const char *missing = values.peak_hold ? nullptr : "Needs Peak hold";
    // Without the waterfall the rows about it have no meaning. Their values are kept
    const bool shown = values.waterfall != Waterfall::Off;
    const auto with_waterfall = [shown](int value, const char *note = nullptr) {
        return shown ? RowValue{.value = value, .note = note} : RowValue{.value = value, .note = "Needs Waterfall", .dead = true};
    };
    // The waveform stands in the place of the curve above the waterfall
    const int wave = values.tx_wave;
    const int flatten = sound_flatten_place(values.sound_flatten);
    const int speed = sound_speed_place(values.sound_speed);
    return {{
        with_note(values.meters_at_top, kMetersNotes),
        {.value = values.smoothing},
        {.value = values.peak_hold},
        {.value = values.pep, .note = missing, .dead = !values.peak_hold},
        {.value = values.peak_fall_ms, .note = missing, .dead = !values.peak_hold},
        with_waterfall(wave, kTxWaveNotes[wave]),
        with_note(values.waterfall, kWaterfallNotes),
        with_waterfall(values.sound_gain_db),
        with_waterfall(values.sound_contrast),
        with_waterfall(static_cast<int>(values.sound_averaging)),
        with_waterfall(flatten, kFlattenNotes[flatten]),
        with_waterfall(static_cast<int>(values.sound_cleaning)),
        with_waterfall(speed, kSpeedNotes[speed]),
    }};
}

}  // namespace ui
