#include <cstring>

#include "states.h"

namespace {
using Radio = ui::RadioState;
using Track = ui::TurnedValue::Track;

// Values of the meters once they have settled
constexpr ui::MeterBlock::Values kVoice = {.power = 0.8f, .power_peak = 1, .alc = 0.5f, .compression = 0.4f, .swr = 0.132f};
constexpr ui::MeterBlock::Values kCarrier = {.power = 1, .power_peak = 1, .alc = 0.5f, .swr = 0.132f};
constexpr ui::MeterBlock::Values kFt8 = {.power = 0.52f, .power_peak = 0.52f, .alc = 0.08f, .swr = 0.132f};
constexpr ui::MeterBlock::Values kBadSwr = {.power = 0.8f, .power_peak = 1, .alc = 0.5f, .swr = 0.5f + 0.6f / 7, .high_swr = true};
constexpr ui::MeterBlock::Values kTune = {.power = 0.2f, .power_peak = 0.2f, .swr = 0.32f};
constexpr ui::MeterBlock::Values signal(float level) { return {.signal = level, .signal_peak = level + 0.05f}; }

struct Filter {
    const char *width;
    ui::FilterGraph::Values graph;
};
constexpr Filter kSsb = {"2.6k", {.low_hz = 200, .high_hz = 2800}};
constexpr Filter kCw = {"500", {.low_hz = 450, .high_hz = 950, .full_scale_hz = 1800}};
constexpr Filter kFsk = {"500", {.low_hz = 1950, .high_hz = 2450}};
constexpr Filter kData = {"2.8k", {.low_hz = 200, .high_hz = 3000}};
constexpr Filter kFm = {"2.6k", {.low_hz = 200, .high_hz = 2800, .full_scale_hz = 5000}};
constexpr Filter kOutline = {
    "2.6k", {.low_hz = 200, .high_hz = 2800, .notch_hz = 1150, .notch_wide = true, .solid = false}};
constexpr Filter kNotch = {"2.6k", {.low_hz = 200, .high_hz = 2800, .notch_hz = 1150, .notch_marked = true}};

constexpr Filter kEqualCuts = {"0", {.low_hz = 1000, .high_hz = 1000}};

struct State {
    const char *name;
    Radio radio;
    ui::MeterBlock::Values meters;
    Filter filter = kSsb;
    bool processor = false;
    bool large_filter = false;
    ui::TurnedValue turned = {};
};
constexpr State kStates[] = {
    {"SSB_receive", Radio::Receive, signal(0.7f)},  // Also for the states that are not in this table
    {"SSB_transmit", Radio::Transmit, kVoice},
    {"Split_transmit", Radio::Transmit, kVoice},
    {"Transmit_with_PROC", Radio::Transmit, kVoice, kSsb, true},
    {"Split_pile_up", Radio::Receive, signal(0.82f)},
    {"CW_with_RIT", Radio::Receive, signal(0.5f), kCw},
    {"CW_transmit", Radio::Transmit, kCarrier, kCw},
    {"FT8_receive", Radio::Receive, signal(0.45f), kData},
    {"FT8_transmit", Radio::Transmit, kFt8, kData},
    {"High_SWR", Radio::Transmit, kBadSwr},
    {"Tuning", Radio::Transmit, kTune},
    {"Choose_tuner_while_tuning", Radio::Transmit, kTune},
    {"Everything_on", Radio::Receive, signal(0.7f), kFsk},
    {"FM_receive", Radio::Receive, signal(0.7f), kFm},
    {"FSK_receive", Radio::Receive, signal(0.7f), kFsk},
    {"Refused_on_air", Radio::Transmit, kVoice},
    {"Choose_tuner_refused_on_air", Radio::Transmit, kVoice},
    {"Refused_without_link", Radio::NoLink, {}},
    {"Link_lost", Radio::NoLink, {}},
    {"Radio_off", Radio::Off, {}},
    {"Nothing_known", Radio::Receive, {}, {"", {}}},
    {"Equal_cuts", Radio::Receive, signal(0.7f), kEqualCuts},
    {"Memory_channel", Radio::Receive, signal(0.7f), kFm},
    {"Lowest_frequency", Radio::Receive, signal(0.3f)},
    {"Turn_notch", Radio::Receive, signal(0.7f), kNotch, false, true},
    {"Outline_filter_with_notch", Radio::Receive, signal(0.7f), kOutline},
    {"Turn_AF_gain", Radio::Receive, signal(0.7f), kSsb, false, false, {"AF GAIN", "AF", "45", Track::Level, 115 / 255.0f}},
    {"Turn_CW_speed", Radio::Receive, signal(0.5f), kCw, false, false, {"CW SPEED", "WPM", "24 WPM", Track::Level, 20 / 56.0f}},
    {"Turn_RF_power", Radio::Receive, signal(0.7f), kSsb, false, false, {"RF POWER", "PWR", "100 W", Track::Level, 1}},
    {"Turn_RF_power_at_high_SWR", Radio::Transmit, kBadSwr, kSsb, false, false, {"RF POWER", "PWR", "100 W", Track::Level, 1}},
    {"Turn_RIT", Radio::Receive, signal(0.5f), kCw, false, false, {"RIT/XIT OFFSET", "OFFSET", "+120 Hz", Track::Offset, 10119 / 19998.0f}},
    {"Turn_NR_level", Radio::Receive, signal(0.7f), kSsb, false, false, {"NR1 LEVEL", "NR1", "5", Track::Level, 4 / 9.0f}},
    {"PROC_level_on_transmit", Radio::Transmit, kVoice, kSsb, true, false, {"PROC INPUT", "IN", "50", Track::Level, 0.5f}},
};
}  // namespace

ui::TopPanelData top_panel_state(const char *name) {
    const State *state = kStates;
    for (const State &s : kStates) {
        if (std::strcmp(s.name, name) == 0) state = &s;
    }
    const bool known = std::strcmp(name, "Nothing_known") != 0;
    return {.radio = state->radio,
            .processor = state->processor,
            .meters = state->meters,
            .clock = "11:26:34",
            .filter = {known ? 'A' : '\0', state->filter.width, state->filter.graph},
            .gains = known ? ui::LevelBox::Gains{115 / 255.0f, 1, false} : ui::LevelBox::Gains{-1, -1, false},
            .turned = state->turned.label[0] != 0 ? &state->turned : nullptr,
            .large_filter_open = state->large_filter,
            .strip_open = strip_open(name)};
}
