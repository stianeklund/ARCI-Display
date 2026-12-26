#include "choices.h"

#include <cstddef>
#include <iterator>

#include "antenna_choice.h"
#include "band_choice.h"
#include "notch.h"

namespace radio {
namespace {

constexpr int kFm = 4, kAm = 5, kFsk = 6, kFskR = 9;  // P1 of MD

struct Option {
    int value;  // As RadioValues and the answers have it
    const char *commands;
};
constexpr Option kModes[] = {{1, "MD1;MD;"}, {2, "MD2;MD;"}, {3, "MD3;MD;"}, {7, "MD7;MD;"},
                             {6, "MD6;MD;"}, {9, "MD9;MD;"}, {5, "MD5;MD;"}, {4, "MD4;MD;"}};
constexpr Option kAgc[] = {{1, "GC1;GC;"}, {2, "GC2;GC;"}, {0, "GC0;GC;"}};
// A level is opened after its kind is on: ARCI refuses it before
constexpr Option kNoiseReduction[] = {{0, "NR0;NR;"}, {1, "NR1;NR;UIRL;"}, {2, "NR2;NR;UIRS;"}};
constexpr Option kNoiseBlanker[] = {
    {0, "NB0;NB;"}, {1, "NB1;NB;UINL;"}, {2, "NB2;NB;UINL;"}, {3, "NB3;NB;UINL;"}};
constexpr Option kNotch[] = {
    {0, "NT00;NT;"}, {1, "NT10;NT;"}, {2, "NT20;NT;BP;UINF;"}, {3, "NT21;NT;BP;UINF;"}};
constexpr Option kFilter[] = {{1, "FL1;FL;"}, {2, "FL2;FL;"}};

template <size_t Count>
int place_of(const Option (&options)[Count], int value) {
    for (size_t i = 0; i < Count; i++) {
        if (options[i].value == value) return static_cast<int>(i);
    }
    return -1;
}

template <size_t Count>
const Option *option_at(const Option (&options)[Count], int place) {
    return place >= 0 && place < static_cast<int>(Count) ? &options[place] : nullptr;
}

const char *level_of_noise_reduction(int value) { return value == 1 ? "UIRL;" : value == 2 ? "UIRS;" : ""; }
const char *level_of_noise_blanker(int value) { return value > 0 ? "UINL;" : ""; }
const char *level_of_notch(int value) { return is_manual_notch(value) ? "BP;UINF;" : ""; }

Pick pick_mode(int option, const ChoiceState &state) {
    if (option == kExtraOption) {
        const TouchResult data = touch(Touch::Data, state.touch);
        Pick result = no_change(state);
        result.kind = data.kind;
        result.commands = data.commands;
        result.values = data.values;
        return result;
    }
    const Option *mode = option_at(kModes, option);
    if (!mode) return no_change(state);
    Pick result = send_commands(state, mode->commands);
    result.cat_mode = mode->value;
    result.closes = true;
    return result;
}

Pick pick_agc(int option, const ChoiceState &state) {
    const Option *agc = option_at(kAgc, option);
    if (!agc) return no_change(state);
    Pick result = send_commands(state, agc->commands);
    result.agc = agc->value;
    result.closes = true;
    return result;
}

// Those with a level stay open, so that the level can be turned
template <size_t Count>
Pick pick_with_level(const Option (&options)[Count], int option, int RadioValues::*field, bool level,
                     const ChoiceState &state) {
    const Option *picked = option_at(options, option);
    if (!picked) return no_change(state);
    Pick result = send_commands(state, picked->commands);
    result.values.*field = picked->value;
    result.closes = !level;
    return result;
}

Pick pick_filter(int option, const ChoiceState &state) {
    const Option *filter = option_at(kFilter, option);
    if (!filter) return no_change(state);
    Pick result = send_commands(state, filter->commands);
    result.values.filter = filter->value;
    // Each filter has its own edges. ARCI can still answer with those of the other one, see section 9 of the plan
    const int mode = state.touch.cat_mode;
    add_commands(result, is_cw(mode) ? "FW;IS;" : mode == kFsk || mode == kFskR ? "FW;" : "SH;SL;");
    return result;
}

// No question: ARCI does not answer MXE, and what the macro changes comes by itself
Pick pick_macro(int option, const ChoiceState &state) {
    using Answers = FKeyCheck::Answers;
    if (state.f_keys.answers == Answers::Missing) return refuse(state, "NO ANSWER");
    if (state.f_keys.answers == Answers::Waiting) return no_change(state);
    constexpr const char *kRun[] = {"MXE1;", "MXE2;", "MXE3;", "MXE4;", "MXE5;", "MXE6;"};
    const bool exists = option >= 0 && option < static_cast<int>(std::size(kRun)) && (state.f_keys.with_macro >> option & 1) != 0;
    if (!exists) return no_change(state);
    Pick result = send_commands(state, kRun[option]);
    result.closes = true;
    return result;
}

}  // namespace

const char *why_not_offered(Touch key, int cat_mode) {
    const bool not_in_fm = key == Touch::Agc || key == Touch::Notch;
    if (cat_mode == kFm && not_in_fm) return "NOT IN FM";
    if (cat_mode == kAm && key == Touch::Notch) return "NOT IN AM";
    return nullptr;
}

Choice choice(Touch key, const ChoiceState &state) {
    const RadioValues &values = state.touch.values;
    const int mode = state.touch.cat_mode;
    Choice result;
    switch (key) {
        case Touch::Mode:
            result.chosen = place_of(kModes, mode);
            if (data_available(mode)) result.extra_on = values.data == 1;
            break;
        case Touch::Agc: result.chosen = place_of(kAgc, state.agc); break;
        case Touch::NoiseReduction:
            result.chosen = place_of(kNoiseReduction, values.noise_reduction);
            result.open_level = level_of_noise_reduction(values.noise_reduction);
            break;
        case Touch::NoiseBlanker:
            result.chosen = place_of(kNoiseBlanker, values.noise_blanker);
            result.open_level = level_of_noise_blanker(values.noise_blanker);
            break;
        case Touch::Notch:
            result.chosen = place_of(kNotch, values.notch);
            result.open_level = level_of_notch(values.notch);
            if (is_cw(mode)) result.unavailable = 1u << NOTCH_AUTO;
            break;
        case Touch::Filter: result.chosen = place_of(kFilter, values.filter); break;
        case Touch::Band:
            result.chosen = band_in_use(state);
            result.unavailable = bands_out_of_reach(state.offset);
            break;
        case Touch::Antenna:
            result.chosen = antenna_in_use(state);
            result.unavailable = antennas_not_available(state);
            break;
        case Touch::Macros:
            if (state.f_keys.answers != FKeyCheck::Answers::All) result.unavailable = 0b111111;
            break;
        default: break;
    }
    return result;
}

Pick pick(Touch key, int option, const ChoiceState &state) {
    if (const std::optional<Pick> refusal = refused(key, state)) return *refusal;
    if (const char *reason = why_not_offered(key, state.touch.cat_mode)) return refuse(state, reason);
    switch (key) {
        case Touch::Mode: return pick_mode(option, state);
        case Touch::Agc: return pick_agc(option, state);
        case Touch::NoiseReduction:
            return pick_with_level(kNoiseReduction, option, &RadioValues::noise_reduction, option > 0, state);
        case Touch::NoiseBlanker:
            return pick_with_level(kNoiseBlanker, option, &RadioValues::noise_blanker, option > 0, state);
        case Touch::Notch:
            if (option == NOTCH_AUTO && is_cw(state.touch.cat_mode)) return refuse(state, "NOT IN CW");
            return pick_with_level(kNotch, option, &RadioValues::notch, is_manual_notch(option), state);
        case Touch::Filter: return pick_filter(option, state);
        case Touch::Band: return pick_band(option, state);
        case Touch::Antenna: return pick_antenna(option, state);
        case Touch::Macros: return pick_macro(option, state);
        default: return no_change(state);
    }
}

}  // namespace radio
