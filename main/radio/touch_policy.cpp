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
constexpr const char *kNotch[] = {"NT00;", "NT10;", "NT20;", "NT21;"};
constexpr const char *kNoiseReduction[] = {"NR0;", "NR1;", "NR2;"};
constexpr const char *kNoiseBlanker[] = {"NB0;", "NB1;", "NB2;", "NB3;"};
constexpr const char *kData[] = {"DA0;", "DA1;"};
constexpr const char *kRit[] = {"RT0;", "RT1;"};
constexpr const char *kXit[] = {"XT0;", "XT1;"};
constexpr const char *kAntenna[] = {"AN099;", "AN199;"};  // 9: leave the receive antenna and the drive output

constexpr int kAutoNotch = 1;
constexpr int kReceivePath = 1, kTransmitPath = 2;  // Bits of RadioValues::tuner

bool is_fsk(int cat_mode) { return cat_mode == 6 || cat_mode == 9; }

bool refused_on_air(Touch touch, const TouchState &state) {
    if (!state.transmitting && !state.tuning) return false;
    switch (touch) {
        case Touch::Tune: return !state.tuning;  // While the tuner works it means stop
        case Touch::Band:
        case Touch::Mode:
        case Touch::Data:
        case Touch::Antenna:
        case Touch::Split:
        case Touch::Xit:
        case Touch::Frequency: return true;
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

int after(int value, size_t count) { return (value + 1) % static_cast<int>(count); }

TouchResult set(const RadioValues &values, int RadioValues::*field, int next, std::span<const char *const> commands,
                std::string_view question) {
    const int now = values.*field;
    if (now < 0 || now >= static_cast<int>(commands.size())) return send(values, question);
    TouchResult result = send(values, commands[next]);
    result.values.*field = next;
    add(result, question);
    return result;
}

TouchResult step(const RadioValues &values, int RadioValues::*field, std::span<const char *const> commands,
                 std::string_view question) {
    return set(values, field, after(values.*field, commands.size()), commands, question);
}

TouchResult touch_notch(const TouchState &state) {
    if (!notch_available(state.cat_mode)) return {.values = state.values};
    int next = after(state.values.notch, std::size(kNotch));
    if (next == kAutoNotch && is_cw(state.cat_mode)) next++;
    return set(state.values, &RadioValues::notch, next, kNotch, "NT;");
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

// Each filter has its own edges. ARCI can still answer with those of the other one, from its cache
TouchResult touch_filter(const TouchState &state) {
    const bool known = state.values.filter == 1 || state.values.filter == 2;
    const int next = state.values.filter == 1 ? 2 : 1;
    TouchResult result = send(state.values, !known ? "FL;" : next == 1 ? "FL1;FL;" : "FL2;FL;");
    if (known) result.values.filter = next;
    add(result, is_cw(state.cat_mode) || is_fsk(state.cat_mode) ? "FW;" : "SH;SL;");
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

bool processor_available(int cat_mode, bool data) {
    return is_cw(cat_mode) || (data_available(cat_mode) && !data);
}

bool notch_available(int cat_mode) { return cat_mode > 0 && cat_mode != 4 && cat_mode != 5; }

bool tuner_in(int tuner) { return tuner > 0 && (tuner & kTransmitPath) != 0; }

bool choice_stays_open(Touch key, const TouchState &state) {
    return state.link && !refused_on_air(key, state);
}

const char *refusal_text(Kind kind) {
    switch (kind) {
        case Kind::Locked: return "LOCKED";
        case Kind::OnAir: return "ON AIR";
        case Kind::LinkLost: return "LINK LOST";
        default: return "";
    }
}

TouchResult touch(Touch touch, const TouchState &state) {
    const RadioValues &values = state.values;
    if (!state.link) return {.kind = Kind::LinkLost, .values = values};
    if (state.locked) return {.kind = Kind::Locked, .values = values};
    if (refused_on_air(touch, state)) return {.kind = Kind::OnAir, .values = values};

    switch (touch) {
        case Touch::Vox: return step(values, &RadioValues::vox, kVox, "VX;");
        case Touch::Processor: return touch_processor(state);
        case Touch::Preamp: return step(values, &RadioValues::preamp, kPreamp, "PA;");
        case Touch::Attenuator: return step(values, &RadioValues::attenuator, kAttenuator, "RA;");
        case Touch::Notch: return touch_notch(state);
        case Touch::NoiseReduction: return step(values, &RadioValues::noise_reduction, kNoiseReduction, "NR;");
        case Touch::NoiseBlanker: return step(values, &RadioValues::noise_blanker, kNoiseBlanker, "NB;");
        case Touch::Data: return touch_data(state);
        case Touch::Split: return touch_split(state);
        case Touch::Rit: return step(values, &RadioValues::rit, kRit, "RT;");
        case Touch::Xit: return step(values, &RadioValues::xit, kXit, "XT;");
        case Touch::Antenna: return step(values, &RadioValues::antenna, kAntenna, "AN;");
        case Touch::Filter: return touch_filter(state);
        case Touch::Tuner: return {.kind = Kind::Open, .values = values};
        case Touch::TunerOut: return set_tuner(values, false, "AC000;AC;");
        case Touch::TunerIn: return set_tuner(values, true, "AC010;AC;");
        case Touch::Tune: return set_tuner(values, true, state.tuning ? "AC010;AC;" : "AC111;AC;");
        // The console's key also switches the drive output and the receive antenna. No command starts all that
        case Touch::Xvtr:
        // Their choices do not exist yet
        case Touch::Mode:
        case Touch::Band:
        case Touch::Agc:
        case Touch::Frequency: break;
    }
    return {.values = values};
}

}  // namespace radio
