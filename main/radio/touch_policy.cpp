#include "touch_policy.h"

#include <span>
#include <string_view>

namespace radio {
namespace {

using Kind = TouchResult::Kind;

constexpr size_t kLongestMessage = 61;  // uart_write_message() refuses more

// The commands for each value, from 0 up
constexpr const char *kVox[] = {"VX0;", "VX1;"};
constexpr const char *kProcessor[] = {"PR0;", "PR1;"};
constexpr const char *kPreamp[] = {"PA0;", "PA1;"};
constexpr const char *kAttenuator[] = {"RA00;", "RA01;"};
constexpr const char *kData[] = {"DA0;", "DA1;"};
constexpr const char *kRit[] = {"RT0;", "RT1;"};
constexpr const char *kXit[] = {"XT0;", "XT1;"};

constexpr int kReceivePath = 1, kTransmitPath = 2;  // Bits of RadioValues::tuner

bool is_fsk(int cat_mode) { return cat_mode == 6 || cat_mode == 9; }

bool only_on_receive(Touch touch, bool tuning) {
    switch (touch) {
        case Touch::Tune: return !tuning;  // While the tuner works it means stop
        case Touch::Band:
        case Touch::Mode:
        case Touch::Data:
        case Touch::Antenna:
        case Touch::Split:
        case Touch::Xit:
        case Touch::Frequency:
        case Touch::Macros: return true;
        default: return false;
    }
}

void add(TouchResult &result, std::string_view commands) {
    const size_t used = std::string_view(result.commands.data()).size();
    if (used + commands.size() > kLongestMessage) return;
    commands.copy(result.commands.data() + used, commands.size());
}

TouchResult send(const RadioValues &values, std::string_view commands) {
    TouchResult result{.kind = Kind::Send, .values = values};
    add(result, commands);
    return result;
}

TouchResult step(const RadioValues &values, int RadioValues::*field, std::span<const char *const> commands,
                 std::string_view question) {
    const int now = values.*field, count = static_cast<int>(commands.size());
    if (now < 0 || now >= count) return send(values, question);
    const int next = (now + 1) % count;
    TouchResult result = send(values, commands[next]);
    result.values.*field = next;
    add(result, question);
    return result;
}

TouchResult touch_processor(const TouchState &state) {
    if (is_cw(state.cat_mode)) {
        if (state.carrier_open) return {.kind = Kind::CloseCarrier, .values = state.values};
        return send(state.values, "UICG;");
    }
    if (!processor_available(state.cat_mode, state.values.data != 0)) return {.values = state.values};
    return step(state.values, &RadioValues::processor, kProcessor, "PR;");
}

TouchResult touch_data(const TouchState &state) {
    if (!data_available(state.cat_mode)) return {.values = state.values};
    TouchResult result = step(state.values, &RadioValues::data, kData, "DA;PR;");
    if (result.values.data == 1) result.values.processor = 0;  // ARCI switches it off before DATA goes on
    return result;
}

// Not IF; as the question: ARCI answers that itself, and with the split from before
TouchResult touch_split(const TouchState &state) {
    // FT can only name VFO A and B, so there is no split to switch on or off here
    if (state.receive == Vfo::Memory) return {.values = state.values};
    const bool on_a = state.receive == Vfo::A;
    if (state.values.split < 0) return send(state.values, "FR;FT;");
    const bool on = state.values.split == 0;
    TouchResult result = on ? send(state.values, on_a ? "FR0;FT1;FR;FT;" : "FR1;FT0;FR;FT;")
                            : send(state.values, on_a ? "FT0;FR;FT;" : "FT1;FR;FT;");
    result.values.split = on ? 1 : 0;
    return result;
}

// The radio ignores the first digit when it is set. Tuning is shown when the radio says so, not before
TouchResult set_tuner(const RadioValues &values, bool in, std::string_view commands) {
    TouchResult result = send(values, commands);
    const int receive_path = values.tuner < 0 ? 0 : values.tuner & kReceivePath;
    result.values.tuner = receive_path | (in ? kTransmitPath : 0);
    return result;
}

}  // namespace

bool is_cw(int cat_mode) { return cat_mode == 3 || cat_mode == 7; }

bool data_available(int cat_mode) { return cat_mode > 0 && !is_cw(cat_mode) && !is_fsk(cat_mode); }

bool in_data_mode(int cat_mode, bool data) {
    return cat_mode == 11 || cat_mode == 12 || (data_available(cat_mode) && data);
}

bool processor_available(int cat_mode, bool data) {
    return is_cw(cat_mode) || (data_available(cat_mode) && !data);
}

bool tuner_on(int tuner) { return tuner > 0 && (tuner & kTransmitPath) != 0; }

Kind refused_on_air(Touch key, const TouchState &state) {
    const bool on_air = state.transmitting || state.tuning;
    if ((!on_air && state.transmit_known) || !only_on_receive(key, state.tuning)) return Kind::Nothing;
    return on_air ? Kind::OnAir : Kind::TransmitUnknown;
}

Kind refused_now(Touch key, const TouchState &state) {
    if (state.remote_lost) return Kind::RemoteLost;
    if (!state.link) return Kind::NoArci;
    if (state.locked) return Kind::Locked;
    return refused_on_air(key, state);
}

bool choice_stays_open(Touch key, const TouchState &state) { return refused_now(key, state) == Kind::Nothing; }

const char *refusal_text(Kind kind) {
    switch (kind) {
        case Kind::Locked: return "LOCKED";
        case Kind::OnAir: return "ON AIR";
        case Kind::TransmitUnknown: return "TX UNKNOWN";
        case Kind::NoArci: return "NO ARCI";
        case Kind::RemoteLost: return "REMOTE LOST";
        default: return "";
    }
}

TouchResult touch(Touch touch, const TouchState &state) {
    const RadioValues &values = state.values;
    if (const Kind refused = refused_now(touch, state); refused != Kind::Nothing) return {.kind = refused, .values = values};

    switch (touch) {
        case Touch::Vox: return step(values, &RadioValues::vox, kVox, "VX;");
        case Touch::Processor: return touch_processor(state);
        case Touch::Preamp: return step(values, &RadioValues::preamp, kPreamp, "PA;");
        case Touch::Attenuator: return step(values, &RadioValues::attenuator, kAttenuator, "RA;");
        case Touch::Data: return touch_data(state);
        case Touch::Split: return touch_split(state);
        case Touch::Rit: return step(values, &RadioValues::rit, kRit, "RT;");
        case Touch::Xit: return step(values, &RadioValues::xit, kXit, "XT;");
        case Touch::Tuner:
        case Touch::Notch:
        case Touch::NoiseReduction:
        case Touch::NoiseBlanker:
        case Touch::Mode:
        case Touch::Band:
        case Touch::Agc:
        case Touch::Antenna:
        case Touch::Filter:
        case Touch::Frequency:
        case Touch::Macros:
        case Touch::Waterfall: return {.kind = Kind::Open, .values = values};
        case Touch::TunerOff: return set_tuner(values, false, "AC000;AC;");
        case Touch::TunerOn: return set_tuner(values, true, "AC010;AC;");
        case Touch::Tune: return set_tuner(values, true, state.tuning ? "AC010;AC;" : "AC111;AC;");
        // The console's key also switches the drive output and the receive antenna. No command starts all that
        case Touch::Xvtr: break;
    }
    return {.values = values};
}

}  // namespace radio
