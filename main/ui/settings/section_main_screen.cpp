#include "settings/section_main_screen.h"

#include <cstdio>

namespace ui {
namespace {

// The options stand in the order of the choices
constexpr const char *kSecondVfo[] = {"SPLIT ONLY", "ALWAYS"};
constexpr const char *kFilter[] = {"OUTLINE", "SOLID"};
constexpr const char *kAntennaKey[] = {"OFF", "ON"};
constexpr const char *kMeters[] = {"1 LARGE", "3 SMALL"};
constexpr const char *kKeyNames[] = {"OFF", "PRESS", "PRESS + HOLD", "TOUCH KEY"};
constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kWaterfall[] = {"OFF", "SMALL", "LARGE"};

// The setting is the time of one step, the text the time of all 30 from full scale to zero
void format_fall_time(int ms, char *out, size_t size) {
    std::snprintf(out, size, "%d.%d s", ms * 3 / 100, ms * 3 / 10 % 10);
}

constexpr const char *kSecondVfoNotes[] = {"Only while SPLIT is on", "Also with SPLIT off"};
constexpr const char *kAntennaKeyNotes[] = {"ANT only shows the antenna", "Tap ANT to choose"};
constexpr const char *kMetersNotes[] = {"ALC and SWR only on transmit", "ALC and SWR always in view"};
constexpr const char *kKeyNamesNotes[] = {"No names above F1-F6", "Macros above F1-F6",
                                          "SPLIT, RIT, XIT move up", "Key F-KEYS at the meter"};
constexpr const char *kWaterfallNotes[] = {"Large frequency", "Small frequency, sound below",
                                           "Frequency at the top"};
constexpr const char *kTxWaveNotes[] = {"Curve on transmit", "Your audio in the curve's place"};

// In the order of MainScreenRow
constexpr RowSpec kRows[kMainScreenRows] = {
    {.label = "VFO B", .options = kSecondVfo},
    {.label = "Filter style", .options = kFilter},
    {.label = "ANT button", .options = kAntennaKey, .first_is_off = true},
    {.label = "F-key labels", .options = kKeyNames, .first_is_off = true},
    {.label = "Waterfall", .options = kWaterfall, .first_is_off = true},
    {.label = "TX waveform", .options = kOffOn, .first_is_off = true},
    {.label = "Meter layout", .options = kMeters},
    {.label = "S-meter smoothing", .note = "Rises fast, falls slowly", .options = kOffOn, .first_is_off = true},
    {.label = "Peak hold", .note = "A mark at the highest S or power", .options = kOffOn, .first_is_off = true},
    {.label = "PEP peak", .note = "Peak mark on transmit, not the bar", .options = kOffOn, .first_is_off = true},
    {.label = "Peak decay", .note = "From full scale to zero", .type = RowType::Slide, .range = {10, 1000, 10},
     .format = format_fall_time},
};

template <typename Choice, size_t kCount>
RowValue with_note(Choice choice, const char *const (&notes)[kCount]) {
    const int value = static_cast<int>(choice);
    return {.value = value, .note = notes[value]};
}

constexpr size_t kLeftRows = static_cast<size_t>(MainScreenRow::MetersAtTop);
static_assert(static_cast<size_t>(MainScreenRow::MetersAtTop) - static_cast<size_t>(MainScreenRow::Waterfall) == kClientRows);

}  // namespace

PageSpec main_screen_page(bool client) {
    static const std::array<RowSpec, kMainScreenRows - kClientRows> without_client = [] {
        std::array<RowSpec, kMainScreenRows - kClientRows> rows;
        for (size_t place = 0; place < rows.size(); place++) {
            rows[place] = kRows[static_cast<size_t>(main_screen_row(static_cast<int>(place), false))];
        }
        return rows;
    }();
    const std::span<const RowSpec> rows = client ? std::span<const RowSpec>(kRows) : without_client;
    return {rows, {"LAYOUT", "METERS"}, client ? kLeftRows : kLeftRows - kClientRows};
}

MainScreenRows main_screen_rows(const MainScreenValues &values, bool client) {
    const char *missing = values.peak_hold ? nullptr : "Needs Peak hold";
    // The waveform stands in the place of the curve above the waterfall. Its value is kept without that
    RowValue tx_wave = with_note(values.tx_wave, kTxWaveNotes);
    if (values.waterfall == Waterfall::Off) tx_wave = {.value = values.tx_wave, .note = "Needs Waterfall", .dead = true};
    const std::array<RowValue, kMainScreenRows> all = {{
        with_note(values.second_vfo_shown, kSecondVfoNotes),
        {.value = values.solid_filter},
        with_note(values.antenna_touch, kAntennaKeyNotes),
        with_note(values.key_names_shown, kKeyNamesNotes),
        with_note(values.waterfall, kWaterfallNotes),
        tx_wave,
        with_note(values.meters_at_top, kMetersNotes),
        {.value = values.smoothing},
        {.value = values.peak_hold},
        {.value = values.pep, .note = missing, .dead = !values.peak_hold},
        {.value = values.peak_fall_ms, .note = missing, .dead = !values.peak_hold},
    }};
    MainScreenRows rows;
    rows.count = client ? kMainScreenRows : kMainScreenRows - kClientRows;
    for (size_t place = 0; place < rows.count; place++) {
        rows.values[place] = all[static_cast<size_t>(main_screen_row(static_cast<int>(place), client))];
    }
    return rows;
}

}  // namespace ui
