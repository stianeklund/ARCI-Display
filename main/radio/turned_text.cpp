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

TurnedText named(const char *label, const char *short_label, Track track) {
    return {.label = label, .short_label = short_label, .track = track};
}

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
        case Control::Power: return with_value(named("RF POWER", "PWR", Track::Level), value, " W");
        case Control::TxMonitor: return with_value(named("TX MONITOR", "MON", Track::Level), value);
        case Control::CwCarrier: return with_value(named("CW CARRIER", "CARR", Track::Level), value, "%");
        case Control::KeyingSpeed: return with_value(named("CW SPEED", "WPM", Track::Level), value, " WPM");
        case Control::Nr1Level: return with_value(named("NR1 LEVEL", "NR1", Track::Level), value);
        case Control::Nr2Speed: return with_value(named("NR2", "NR2", Track::Level), 2 * (value + 1), " ms");
        case Control::NbLevel: return with_value(named("NB LEVEL", "NB", Track::Level), value);
        case Control::ProcInput: return with_value(named("PROC INPUT", "IN", Track::Level), value);
        case Control::ProcOutput: return with_value(named("PROC OUTPUT", "OUT", Track::Level), value);
        case Control::Notch: return with_value(named("NOTCH", "NOTCH", Track::None), notch_hz(value), " Hz");
        case Control::IfShift: return with_value(named("IF SHIFT", "SHIFT", Track::None), value, " Hz");
        case Control::RitXitOffset: return with_offset(named("RIT/XIT OFFSET", "OFFSET", Track::Offset), value);
        case Control::DataMode: return with_word(named("DATA", "DATA", Track::None), value != 0 ? "ON" : "OFF");
        case Control::AfGain: {
            const TurnedText turned = named("AF GAIN", "AF", Track::Level);
            return value == 0 ? with_word(turned, "MUTED") : with_value(turned, gain_percent(value));
        }
        case Control::RfGain: return with_value(named("RF GAIN", "RF", Track::Level), gain_percent(value));
    }
    return {};
}

}  // namespace radio
