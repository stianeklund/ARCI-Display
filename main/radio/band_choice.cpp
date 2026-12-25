#include "band_choice.h"

#include <cinttypes>
#include <cstdio>
#include <optional>
#include <string_view>

#include "bands.h"

namespace radio {
namespace {

using Kind = TouchResult::Kind;

constexpr int kLsb = 1, kUsb = 2;  // P1 of MD

// Empty when all is known that says where a frequency goes
std::string_view missing(const ChoiceState &state) {
    if (!state.vfo.split_known) return "FR;FT;";
    if (state.offset.kind == TransverterOffset::Kind::Unknown) return "UIXD;EX0560000;XO;";
    return {};
}

// The band in use must be known too. A memory channel is left for VFO A, so that is what counts then
std::string_view missing_for_band(const ChoiceState &state) {
    if (const std::string_view questions = missing(state); !questions.empty()) return questions;
    const bool on_b = state.vfo.in_use() == Vfo::B;
    if ((on_b ? state.vfo.b_hz : state.vfo.a_hz) != 0) return {};
    return on_b ? "FB;" : "FA;";
}

// A memory channel is left for VFO A: which VFO was in use before it is not known
Pick send_frequency(uint32_t number, const ChoiceState &state) {
    const Vfo vfo = state.vfo.in_use();
    const bool on_b = vfo == Vfo::B, on_memory = vfo == Vfo::Memory;
    char text[40];
    std::snprintf(text, sizeof(text), "%sF%c%011" PRIu32 ";%sF%c;", on_memory ? "FR0;" : "", on_b ? 'B' : 'A', number,
                  on_memory ? "FR;FT;" : "", on_b ? 'B' : 'A');
    Pick result = send_commands(state, text);
    result.closes = true;
    return result;
}

// With BU a band has its own sideband. A frequency does not change it. DATA keeps the one it has
void set_sideband(Pick &pick, uint32_t hz, const ChoiceState &state) {
    const int mode = state.touch.cat_mode;
    if ((mode != kLsb && mode != kUsb) || state.touch.values.data == 1 || state.vfo.in_use() == Vfo::Memory) return;
    const bool upper = hz >= 10'000'000 || kBands[band_index(hz)].cat_number < 0;  // 60 m has the upper one
    pick.cat_mode = upper ? kUsb : kLsb;
    if (pick.cat_mode != mode) add_commands(pick, upper ? "MD2;MD;" : "MD1;MD;");
}

uint32_t start_of(const Band &band, const ChoiceState &state) {
    const bool sixty = band.cat_number < 0;
    const uint32_t last = state.last_60m_hz;
    return sixty && last >= band.low_hz && last <= band.high_hz ? last : band.start_hz;
}

}  // namespace

int band_in_use(const ChoiceState &state) { return radio_band_index(state.vfo.hz_in_use()); }

uint32_t bands_out_of_reach(const TransverterOffset &offset) {
    if (!offset.active() || offset.kind == TransverterOffset::Kind::Unknown) return 0;
    uint32_t bits = 0;
    for (size_t i = 0; i < kBands.size(); i++) {
        if (!number_to_send(kBands[i].start_hz, offset)) bits |= 1u << i;
    }
    return bits;
}

// BU goes to where the radio was last in that band. In the band it is in already BU goes to the next of its places,
// so that must not be sent. BU knows nothing of the transverter, and is not for the transmit VFO of TF-SET
Pick pick_band(int option, const ChoiceState &state) {
    if (option == kExtraOption) {
        Pick result = no_change(state);
        result.kind = Kind::Open;
        return result;
    }
    if (option < 0 || option >= static_cast<int>(kBands.size())) return no_change(state);
    if (const std::string_view questions = missing_for_band(state); !questions.empty()) return send_commands(state, questions);

    const Band &band = kBands[option];
    if (option == band_in_use(state)) {
        Pick result = no_change(state);
        result.closes = true;
        return result;
    }
    const Vfo vfo = state.vfo.in_use();
    if (band.cat_number < 0 || state.offset.active() || vfo != state.vfo.receive) {
        const uint32_t hz = start_of(band, state);
        const std::optional<uint32_t> number = number_to_send(hz, state.offset);
        if (!number) return refuse(state, "OUT OF RANGE");
        Pick result = send_frequency(*number, state);
        set_sideband(result, hz, state);
        result.message = band.name;
        return result;
    }

    Pick result = send_commands(state, vfo == Vfo::Memory ? "FR0;" : "");
    if (vfo != Vfo::Memory || option != radio_band_index(state.vfo.a_hz)) {
        const char command[] = {'B', 'U', '0', static_cast<char>('0' + band.cat_number), ';', '\0'};
        add_commands(result, command);
    }
    add_commands(result, vfo == Vfo::Memory ? "FR;FT;MD;DA;FA;" : vfo == Vfo::B ? "MD;DA;FB;" : "MD;DA;FA;");
    result.message = band.name;
    result.closes = true;
    return result;
}

Pick set_frequency(const FrequencyEntry &entry, const ChoiceState &state) {
    if (const std::optional<Pick> refusal = refused(Touch::Frequency, state)) return *refusal;
    if (entry.empty()) {
        Pick result = no_change(state);
        result.closes = true;
        return result;
    }
    if (const std::string_view questions = missing(state); !questions.empty()) return send_commands(state, questions);
    const std::optional<uint32_t> hz = entry.hz(state.offset);
    const std::optional<uint32_t> number = hz ? number_to_send(*hz, state.offset) : std::nullopt;
    if (!number) return refuse(state, "OUT OF RANGE");
    return send_frequency(*number, state);
}

}  // namespace radio
