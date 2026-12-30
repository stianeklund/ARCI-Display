#include "settings/section_waterfall.h"

#include <cstdio>

#include "main_screen/sound_strip.h"

namespace ui {
namespace {

// The options stand in the order of the choices
constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kWaterfall[] = {"OFF", "SMALL", "LARGE"};
constexpr const char *kDeckSize[] = {"SLIM", "TALL"};
constexpr const char *kColors[] = {"BLUE", "CLASSIC"};
constexpr const char *kSpeed[] = {"RAPID", "FAST", "SLOW", "LONG"};  // In the order of kSoundSpeeds
constexpr const char *kListenView[] = {"3.4 kHz", "5 kHz"};
constexpr const char *kAveraging[] = {"OFF", "LOW", "MEDIUM", "HIGH"};  // In the order of SoundAveraging
constexpr const char *kFlatten[] = {"OFF", "AUTO", "ON"};              // In the order of kSoundFlattens
constexpr const char *kCleaning[] = {"OFF", "LOW", "HIGH"};             // In the order of SoundCleaning

constexpr const char *kWaterfallNotes[] = {"Large frequency", "Small frequency, sound below",
                                           "Frequency at the top"};
constexpr const char *kDeckSizeNotes[] = {"One line, more waterfall", "Two lines with headings"};
constexpr const char *kColorsNotes[] = {"Noise black, signals blue and white", "Noise dark blue, signals to red"};
constexpr const char *kSpeedNotes[] = {"About 60 rows a second", "About 30 rows a second", "Twice as far back",
                                       "Over a minute, for FT8"};
constexpr const char *kTxWaveNotes[] = {"Curve on transmit", "Your audio in the curve's place"};
constexpr const char *kFlattenNotes[] = {"Levels received noise", "On in DATA modes", "Levels received noise"};

void format_contrast(int value, char *out, size_t size) { std::snprintf(out, size, "%d", value); }

// In the order of WaterfallRow
constexpr RowSpec kRows[kWaterfallRows] = {
    {.label = "Waterfall", .options = kWaterfall, .first_is_off = true},
    {.label = "Deck size", .options = kDeckSize},
    {.label = "Colors", .options = kColors},
    {.label = "Speed", .options = kSpeed},
    {.label = "TX waveform", .options = kOffOn, .first_is_off = true},
    {.label = "SSB view in LISTEN", .note = "How wide the radio opens in SSB", .options = kListenView},
    {.label = "Gain", .note = "Higher shows weaker sounds", .type = RowType::Step,
     .range = {-kSoundGainMost, kSoundGainMost, 1}, .format = format_sound_gain},
    {.label = "Contrast", .note = "Higher sets signals apart", .type = RowType::Step,
     .range = {0, kSoundContrastMost, 1}, .format = format_contrast},
    {.label = "Averaging", .note = "Calms the noise", .options = kAveraging, .first_is_off = true},
    {.label = "Flatten", .options = kFlatten, .first_is_off = true},
    {.label = "Noise cleaning", .note = "Darkens received noise", .options = kCleaning, .first_is_off = true},
};

constexpr auto kRowsWithoutListen = [] {
    std::array<RowSpec, kWaterfallRows - 1> rows{};
    for (size_t i = 0; i < rows.size(); i++) rows[i] = kRows[static_cast<size_t>(waterfall_row(static_cast<int>(i), false))];
    return rows;
}();

template <typename Choice, size_t kCount>
RowValue with_note(Choice choice, const char *const (&notes)[kCount]) {
    const int value = static_cast<int>(choice);
    return {.value = value, .note = notes[value]};
}

}  // namespace

PageSpec waterfall_page(bool listen) {
    const size_t right = static_cast<size_t>(WaterfallRow::SoundGain);
    if (listen) return {kRows, {"VIEW", "SIGNAL"}, right};
    return {kRowsWithoutListen, {"VIEW", "SIGNAL"}, right - 1};
}

WaterfallShown waterfall_rows(const WaterfallValues &values, bool listen) {
    // Without the waterfall the rows about its picture have no meaning. Their values are kept
    const bool shown = values.waterfall != Waterfall::Off;
    const auto with_waterfall = [shown](int value, const char *note = nullptr) {
        return shown ? RowValue{.value = value, .note = note} : RowValue{.value = value, .note = "Needs Waterfall", .dead = true};
    };
    // The deck stands below the small waterfall only
    RowValue deck = with_note(values.deck_size, kDeckSizeNotes);
    if (values.waterfall != Waterfall::Small) {
        deck.note = "Needs Waterfall SMALL";
        deck.dead = true;
    }
    const int colors = static_cast<int>(values.sound_colors);
    const int speed = sound_speed_place(values.sound_speed);
    // The waveform stands in the place of the curve above the waterfall
    const int wave = values.tx_wave;
    const int flatten = sound_flatten_place(values.sound_flatten);
    const std::array<RowValue, kWaterfallRows> all = {{
        with_note(values.waterfall, kWaterfallNotes),
        deck,
        with_waterfall(colors, kColorsNotes[colors]),
        with_waterfall(speed, kSpeedNotes[speed]),
        with_waterfall(wave, kTxWaveNotes[wave]),
        {.value = static_cast<int>(values.listen_view)},
        with_waterfall(values.sound_gain_db),
        with_waterfall(values.sound_contrast),
        with_waterfall(static_cast<int>(values.sound_averaging)),
        with_waterfall(flatten, kFlattenNotes[flatten]),
        with_waterfall(static_cast<int>(values.sound_cleaning)),
    }};
    WaterfallShown rows{.values = {}, .count = kWaterfallRows - (listen ? 0 : 1)};
    for (size_t i = 0; i < rows.count; i++) rows.values[i] = all[static_cast<size_t>(waterfall_row(static_cast<int>(i), listen))];
    return rows;
}

}  // namespace ui
