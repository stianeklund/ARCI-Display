#include "turned_text.h"

#include <cstdio>
#include <cstdlib>

namespace radio {
namespace {

using Track = TurnedText::Track;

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

TurnedText place_in_filter(FilterControl control, int hz) {
    const auto text = [hz](const char *label, const char *short_label) {
        return with_value(without_track(label, short_label), hz, " Hz");
    };
    switch (control) {
        case FilterControl::LowCut: return text("LOW CUT", "LO CUT");
        case FilterControl::HighCut: return text("HIGH CUT", "HI CUT");
        case FilterControl::Width: return text("FILTER WIDTH", "WIDTH");
        case FilterControl::Shift: return text("IF SHIFT", "SHIFT");
        case FilterControl::Notch: break;
    }
    return text("NOTCH", "NOTCH");
}

}  // namespace

int gain_percent(int gain) { return (gain * 100 + 127) / 255; }

TurnedText turned_text(const FilterReadings &readings, FilterControl control) {
    return place_in_filter(control, hz_of(readings, control));
}

TurnedText turned_text(const Adjustment &adjustment) {
    const int value = adjustment.value;
    switch (adjustment.control) {
        case Control::Power: return with_value(level("RF POWER", "PWR", kPowerTicks), value, " W");
        case Control::TxMonitor: return with_value(level("TX MONITOR", "MON", kMonitorTicks, Judge::Alc), value);
        case Control::CwCarrier: return with_value(level("CW CARRIER", "CARR", kPercentTicks, Judge::Alc), value, "%");
        case Control::KeyingSpeed: return with_value(level("CW SPEED", "SPEED", kSpeedTicks), value, " WPM");
        case Control::Nr1Level: return with_value(level("NR1 LEVEL", "NR1", kTenStepsTicks), value);
        case Control::Nr2Speed: return with_value(level("NR2", "NR2", kNr2Ticks), 2 * (value + 1), " ms");
        case Control::NbLevel: return with_value(level("NB LEVEL", "NB", kTenStepsTicks), value);
        case Control::ProcInput: return with_value(level("PROC INPUT", "IN", kPercentTicks, Judge::Compression), value);
        case Control::ProcOutput: return with_value(level("PROC OUTPUT", "OUT", kPercentTicks, Judge::Alc), value);
        case Control::Notch: return place_in_filter(FilterControl::Notch, notch_hz(value));
        case Control::IfShift: return place_in_filter(FilterControl::Shift, value);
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
