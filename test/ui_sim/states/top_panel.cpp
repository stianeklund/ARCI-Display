#include <cstring>

#include "states.h"

namespace {
using Radio = ui::RadioState;
using Track = ui::TurnedValue::Track;
using Judge = ui::TurnedValue::Judge;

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
constexpr ui::TurnedValue kPower = {"RF POWER", "PWR", "100 W", Track::Level, 1, Judge::Swr,
                                    {{{"5", 0}, {"25", 20 / 95.0f}, {"50", 45 / 95.0f}, {"75", 70 / 95.0f}, {"100", 1}}}};
constexpr ui::TurnedValue kCwSpeed = {"CW SPEED", "SPEED", "24 WPM", Track::Level, 20 / 56.0f, Judge::Swr,
                                      {{{"4", 0}, {"20", 16 / 56.0f}, {"40", 36 / 56.0f}, {"60", 1}}}};
constexpr ui::TurnedValue kOffset = {"RIT/XIT OFFSET", "OFFSET", "+120 Hz", Track::Offset, 10119 / 19998.0f, Judge::Swr,
                                     {{{"\u221210k", 0}, {"+10k", 1}}}};
constexpr ui::TurnedValue kProcInput = {"PROC INPUT", "IN", "50", Track::Level, 0.5f, Judge::Compression};
constexpr ui::TurnedValue kLowCut = {"LOW CUT", "LO CUT", "200 Hz", Track::None};
constexpr ui::TurnedValue af_gain(const char *text, float value) {
    return {"AF GAIN", "AF", text, Track::Level, value, Judge::Swr, {{{"0", 0}, {"50", 128 / 255.0f}, {"100", 1}}}};
}

constexpr ui::TurnedValue one_to_ten(const char *label, const char *name, const char *text, int level) {
    return {label, name, text, Track::Level, (level - 1) / 9.0f, Judge::Swr, {{{"1", 0}, {"5", 4 / 9.0f}, {"10", 1}}}};
}

constexpr Filter kNotch = {"2.6k", {.low_hz = 200, .high_hz = 2800, .notch_hz = 1150, .notch_marked = true}};

constexpr Filter kUnmarkedNotch = {"2.6k", {.low_hz = 200, .high_hz = 2800, .notch_hz = 1150}};
constexpr Filter kWideNotch = {"2.6k", {.low_hz = 200, .high_hz = 2800, .notch_hz = 2680, .notch_wide = true, .notch_marked = true}};
constexpr Filter kCwNotch = {"500", {.low_hz = 450, .high_hz = 950, .full_scale_hz = 1800, .notch_hz = 810, .notch_marked = true}};
constexpr Filter kEqualCuts = {"0", {.low_hz = 1000, .high_hz = 1000}};
constexpr Filter kListening = {
    "2.6k", {.low_hz = 400, .high_hz = 3000, .notch_hz = 1150, .radio_low_hz = 200, .radio_high_hz = 3400}};

// The last minute: noise, a station below S9, one transmission, and its answer well above
constexpr ui::BesideBlock::History kLastMinute = {
    5,  6,  5,  4,  5,  7,  11, 13, 12, 14, 13, 9,  12, 13, 14, 12, 6,  5,  4,  5,
    5,  4,  11, 14, 12, 13, 14, 12, 13, 5,  6,  -1, 5,  7,  18, 21, 22, 20, 19, 22,
    23, 21, 17, 20, 22, 21, 8,  6,  5,  19, 20, 22, 18, 21, 23, 20, 12, 6,  5,  6};

struct State {
    const char *name;
    Radio radio;
    ui::MeterBlock::Values meters;
    Filter filter = kSsb;
    bool processor = false;
    bool large_filter = false;
    ui::TurnedValue turned = {};
    bool muted = false;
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
    {"Choose_AGC_on_transmit", Radio::Transmit, kVoice},
    {"Choose_band_refused_on_air", Radio::Transmit, kVoice},
    {"Choose_mode_in_CW", Radio::Receive, signal(0.5f), kCw},
    {"Choose_NR_off", Radio::Receive, signal(0.5f), kCw},
    {"Choose_mode_with_DATA_on", Radio::Receive, signal(0.45f), kData},
    {"Choose_tuner_turn_AF_gain", Radio::Receive, signal(0.7f), kSsb, false, false, af_gain("45", 115 / 255.0f)},
    {"Choose_tuner_split_pile_up", Radio::Receive, signal(0.82f)},
    {"Choose_tuner_split_transmit", Radio::Transmit, kVoice},
    {"Refused_without_link", Radio::NoLink, {}},
    {"Link_lost", Radio::NoLink, {}},
    {"Remote_lost", Radio::NoLink, {}},
    {"Radio_off", Radio::Off, {}},
    {"Nothing_known", Radio::Receive, {}, {"", {}}},
    {"Equal_cuts", Radio::Receive, signal(0.7f), kEqualCuts},
    {"Memory_channel", Radio::Receive, signal(0.7f), kFm},
    {"Lowest_frequency", Radio::Receive, signal(0.3f)},
    {"Turn_notch", Radio::Receive, signal(0.7f), kNotch, false, true},
    {"Set_notch_by_touch", Radio::Receive, signal(0.7f), kNotch, false, true},
    {"Set_wide_notch_near_an_edge", Radio::Receive, signal(0.7f), kWideNotch, false, true},
    {"Set_notch_in_CW", Radio::Receive, signal(0.5f), kCwNotch, false, true},
    {"Filter_by_touch_with_notch", Radio::Receive, signal(0.7f), kUnmarkedNotch, false, true},
    {"Filter_by_touch", Radio::Receive, signal(0.7f), kSsb, false, true},
    {"Filter_by_touch_in_CW", Radio::Receive, signal(0.5f), kCw, false, true},
    {"Choose_notch", Radio::Receive, signal(0.7f), kSsb, false, true},
    {"Turn_low_cut", Radio::Receive, signal(0.7f), kSsb, false, true},
    {"Turn_CW_width", Radio::Receive, signal(0.5f), kCw, false, true},
    {"Turn_high_cut_on_transmit", Radio::Transmit, kVoice, kSsb, false, true},
    {"Outline_filter_with_notch", Radio::Receive, signal(0.7f), kOutline},
    {"Turn_AF_gain", Radio::Receive, signal(0.7f), kSsb, false, false, af_gain("45", 115 / 255.0f)},
    {"Turn_CW_speed", Radio::Receive, signal(0.5f), kCw, false, false, kCwSpeed},
    {"Turn_RF_power", Radio::Receive, signal(0.7f), kSsb, false, false, kPower},
    {"Turn_RF_power_at_high_SWR", Radio::Transmit, kBadSwr, kSsb, false, false, kPower},
    {"Turn_RIT", Radio::Receive, signal(0.5f), kCw, false, false, kOffset},
    {"Turn_DATA", Radio::Receive, signal(0.7f), kSsb, false, false, {"DATA", "DATA", "ON", Track::None}},
    {"Turn_NR_level", Radio::Receive, signal(0.7f), kSsb, false, false, one_to_ten("NR1 LEVEL", "NR1", "5", 5)},
    {"Choose_NR", Radio::Receive, signal(0.7f), kSsb, false, false, one_to_ten("NR1 LEVEL", "NR1", "5", 5)},
    {"Choose_NB", Radio::Receive, signal(0.7f), kSsb, false, false, one_to_ten("NB LEVEL", "NB", "4", 4)},
    {"Choose_AGC_turn_low_cut", Radio::Receive, signal(0.7f), kSsb, false, false, kLowCut},
    {"Choose_AGC_on_transmit_turn_low_cut", Radio::Transmit, kVoice, kSsb, false, false, kLowCut},
    {"PROC_level_on_transmit", Radio::Transmit, kVoice, kSsb, true, false, kProcInput},
    // Only with one large meter
    {"Listening", Radio::Receive, signal(0.7f), kListening},
    {"Split_CW", Radio::Receive, signal(0.82f), kCw},
    {"Muted", Radio::Receive, signal(0.7f), kSsb, false, false, {}, true},
    {"Turn_NR2_speed", Radio::Receive, signal(0.7f), kSsb, false, false,
     {"NR2", "NR2", "10 ms", Track::Level, 4 / 9.0f, Judge::Swr, {{{"2", 0}, {"20", 1}}}}},
    {"AF_gain_muted", Radio::Receive, signal(0.7f), kSsb, false, false, af_gain("MUTED", 0)},
    {"Turn_PROC_output_on_transmit", Radio::Transmit, kVoice, kSsb, true, false,
     {"PROC OUTPUT", "OUT", "50", Track::Level, 0.5f, Judge::Alc}},
    {"Turn_CW_carrier_on_transmit", Radio::Transmit, kCarrier, kCw, false, false,
     {"CW CARRIER", "CARR", "50%", Track::Level, 0.5f, Judge::Alc}},
    {"Turn_RIT_on_transmit", Radio::Transmit, kCarrier, kCw, false, false, kOffset},
    {"Turn_CW_speed_on_transmit", Radio::Transmit, kCarrier, kCw, false, false, kCwSpeed},
};

const State *find_state(const char *name) {
    for (const State &state : kStates) {
        if (std::strcmp(state.name, name) == 0) return &state;
    }
    return nullptr;
}
}  // namespace

ui::TopPanelData top_panel_state(const char *name) {
    const State *state = find_state(name);
    if (state == nullptr) state = kStates;
    const bool known = std::strcmp(name, "Nothing_known") != 0;
    const bool sent = std::strcmp(name, "Nothing_sent") != 0;
    return {.radio = state->radio,
            .remote_lost = std::strcmp(name, "Remote_lost") == 0,
            .processor = state->processor,
            .meters = state->meters,
            .clock = "11:26:34",
            .filter = {known ? 'A' : '\0', state->filter.width, state->filter.graph,
                       std::strcmp(name, "Listening") == 0},
            .beside = {.history = kLastMinute, .power = sent ? "95 W" : "\xE2\x80\x93", .swr = sent ? "1.2" : "\xE2\x80\x93"},
            .muted = known && state->muted,
            .turned = state->turned.label[0] != 0 ? &state->turned : nullptr,
            .large_filter_open = state->large_filter,
            .strip_open = strip_open(name)};
}
