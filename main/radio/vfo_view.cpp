#include "vfo_view.h"

namespace radio {
namespace {

constexpr uint32_t kLowestHz = 30'000;
constexpr uint32_t kHighestHz = 999'999'999;  // With a transverter. The screens have room for nine digits
constexpr int kLastChannel = 999;

void take_frequency(uint32_t &known, uint32_t hz) {
    if (hz >= kLowestHz && hz <= kHighestHz) known = hz;
}

constexpr char letter(Vfo vfo) { return vfo == Vfo::A ? 'A' : vfo == Vfo::B ? 'B' : 'M'; }

constexpr Vfo other(Vfo vfo) {
    if (vfo == Vfo::Memory) return Vfo::Memory;
    return vfo == Vfo::A ? Vfo::B : Vfo::A;
}

}  // namespace

void VfoView::set_state(const VfoState &state) {
    VfoState next = state;
    next.a_hz = state_.a_hz;
    next.b_hz = state_.b_hz;
    next.memory_hz = state_.memory_hz;
    take_frequency(next.a_hz, state.a_hz);
    take_frequency(next.b_hz, state.b_hz);
    take_frequency(next.memory_hz, state.memory_hz);
    if (state.memory_channel < 0 || state.memory_channel > kLastChannel) next.memory_channel = state_.memory_channel;

    // The name can be changed while the radio is on a VFO, so it is only valid until memory mode ends
    if (next.receive != Vfo::Memory || next.memory_channel != state_.memory_channel) {
        name_known_ = false;
        name_ = {};
    }
    state_ = next;
    update();
}

void VfoView::set_transmitting(bool transmitting) {
    transmitting_ = transmitting;
    update();
}

void VfoView::memory_answer(int channel, std::string_view name) {
    if (state_.receive != Vfo::Memory || channel < 0 || channel != state_.memory_channel) return;
    name_known_ = true;
    name_ = {};
    name.copy(name_.data(), name_.size() - 1);
    update();
}

uint32_t VfoView::frequency(Vfo vfo) const {
    switch (vfo) {
        case Vfo::A: return state_.a_hz;
        case Vfo::B: return state_.b_hz;
        case Vfo::Memory: return state_.memory_hz;
    }
    return 0;
}

void VfoView::update() {
    const bool transmit_side = state_.split && (transmitting_ || state_.tf_set);
    const Vfo main = transmit_side ? state_.transmit : state_.receive;
    const Vfo second = other(main);
    const bool on_memory = main == Vfo::Memory;

    // While a frequency is not known the last one stays, instead of a flash of zeros
    if (const uint32_t hz = frequency(main); hz != 0) shown_.main_hz = hz;
    if (const uint32_t hz = frequency(second); hz != 0 && !on_memory) shown_.second_hz = hz;
    shown_.main_vfo = letter(main);
    shown_.second_vfo = letter(second);
    shown_.split = state_.split;
    shown_.split_known = state_.split_known;
    shown_.second_shown = state_.split && !on_memory;
    shown_.memory_channel = on_memory ? state_.memory_channel : -1;
    shown_.memory_name_known = on_memory && name_known_;
    shown_.memory_name = {};
    if (on_memory) shown_.memory_name = name_;
}

}  // namespace radio
