#include "turned_text.h"

#include <cstdio>
#include <cstdlib>

namespace radio {
namespace {

using Track = TurnedText::Track;

constexpr int kNotchPositions = 127;

// Kenwood does not say what a position is in Hz. This is the same estimate as in passband_from_radio.cpp, to 10 Hz
int notch_hz(int position) {
    constexpr int kLowestHz = 300, kHighestHz = 3000;
    const int tens = kNotchPositions * 10;
    return kLowestHz + (position * (kHighestHz - kLowestHz) + tens / 2) / tens * 10;
}

using Judge = TurnedText::Judge;
using Tick = TurnedText::Tick;

constexpr Tick kPowerTicks[] = {{5, "5"}, {25, "25"}, {50, "50"}, {75, "75"}, {100, "100"}};
constexpr Tick kMonitorTicks[] = {{0, "0"}, {10, "10"}, {20, "20"}};
constexpr Tick kPercentTicks[] = {{0, "0"}, {50, "50"}, {100, "100"}};
constexpr Tick kSpeedTicks[] = {{4, "4"}, {20, "20"}, {40, "40"}, {60, "60"}};
constexpr Tick kTenStepsTicks[] = {{1, "1"}, {5, "5"}, {10, "10"}};
constexpr Tick kNr2Ticks[] = {{0, "2"}, {9, "20"}};  // ms
constexpr Tick kGainTicks[] = {{0, "0"}, {128, "50"}, {255, "100"}};
constexpr Tick kOffsetTicks[] = {{-9999, "\xE2\x88\x92" "10k"}, {9999, "+10k"}};  // U+2212

TurnedText level(const char *label, const char *short_label, std::span<const Tick> ticks, Judge judge = Judge::Swr) {
    return {.label = label, .short_label = short_label, .track = Track::Level, .judge = judge, .ticks = ticks};
}

TurnedText without_track(const char *label, const char *short_label) { return {.label = label, .short_label = short_label}; }

TurnedText with_value(TurnedText turned, int value, const char *unit = "") {
    snprintf(turned.text.data(), turned.text.size(), "%d%s", value, unit);
    return turned;
}

TurnedText with_word(TurnedText turned, const char *word) {
    snprintf(turned.text.data(), turned.text.size(), "%s", word);
    return turned;
}

TurnedText with_offset(TurnedText turned, int hz) {
    const char *sign = hz > 0 ? "+" : hz < 0 ? "\xE2\x88\x92" : "";  // U+2212
    snprintf(turned.text.data(), turned.text.size(), "%s%d Hz", sign, std::abs(hz) % 10'000);
    return turned;
}

}  // namespace

int gain_percent(int gain) { return (gain * 100 + 127) / 255; }

TurnedText turned_text(const Adjustment &adjustment) {
    const int value = adjustment.value;
    switch (adjustment.control) {
        case Control::Power: return with_value(level("RF POWER", "PWR", kPowerTicks), value, " W");
        case Control::TxMonitor: return with_value(level("TX MONITOR", "MON", kMonitorTicks, Judge::Alc), value);
        case Control::CwCarrier: return with_value(level("CW CARRIER", "CARR", kPercentTicks, Judge::Alc), value, "%");
        case Control::KeyingSpeed: return with_value(level("CW SPEED", "WPM", kSpeedTicks), value, " WPM");
        case Control::Nr1Level: return with_value(level("NR1 LEVEL", "NR1", kTenStepsTicks), value);
        case Control::Nr2Speed: return with_value(level("NR2", "NR2", kNr2Ticks), 2 * (value + 1), " ms");
        case Control::NbLevel: return with_value(level("NB LEVEL", "NB", kTenStepsTicks), value);
        case Control::ProcInput: return with_value(level("PROC INPUT", "IN", kPercentTicks, Judge::Compression), value);
        case Control::ProcOutput: return with_value(level("PROC OUTPUT", "OUT", kPercentTicks, Judge::Alc), value);
        case Control::Notch: return with_value(without_track("NOTCH", "NOTCH"), notch_hz(value), " Hz");
        case Control::IfShift: return with_value(without_track("IF SHIFT", "SHIFT"), value, " Hz");
        case Control::RitXitOffset:
            return with_offset({.label = "RIT/XIT OFFSET", .short_label = "OFFSET", .track = Track::Offset, .ticks = kOffsetTicks}, value);
        case Control::DataMode: return with_word(without_track("DATA", "DATA"), value != 0 ? "ON" : "OFF");
        case Control::AfGain: {
            const TurnedText turned = level("AF GAIN", "AF", kGainTicks);
            return value == 0 ? with_word(turned, "MUTED") : with_value(turned, gain_percent(value));
        }
        case Control::RfGain: return with_value(level("RF GAIN", "RF", kGainTicks), gain_percent(value));
    }
    return {};
}

}  // namespace radio
