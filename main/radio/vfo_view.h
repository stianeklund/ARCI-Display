// Which frequencies the main screen shows, and what stands beside them: the VFO letters, or a memory channel and its name.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace radio {

enum class Vfo : uint8_t { A, B, Memory };

// What the parser knows. Frequencies are the ones to show, after the transverter offset
struct VfoState {
    uint32_t a_hz = 0, b_hz = 0, memory_hz = 0;
    Vfo receive = Vfo::A, transmit = Vfo::A;
    bool split = false;
    bool split_known = false;
    bool tf_set = false;
    int memory_channel = -1;  // From IF, 0 to 999. -1: not known yet

    uint32_t hz(Vfo vfo) const { return vfo == Vfo::A ? a_hz : vfo == Vfo::B ? b_hz : memory_hz; }
    // The one the operator works on while receiving. During TF-SET that is the transmit VFO
    Vfo in_use() const { return split && tf_set ? transmit : receive; }
    uint32_t hz_in_use() const { return hz(in_use()); }

    bool operator==(const VfoState &) const = default;
};

class VfoView {
public:
    struct Shown {
        uint32_t main_hz = 0, second_hz = 0;  // 0 until the first frequency is known
        char main_vfo = 'A', second_vfo = 'B';  // A, B or M
        bool split = false;
        bool split_known = false;
        bool second_shown = false;
        int memory_channel = -1;  // -1: the main frequency is not a memory channel
        bool memory_name_known = false;  // Stays false until the radio has answered. The name can be empty
        std::array<char, 9> memory_name = {};
    };

    void set_state(const VfoState &state);
    void set_transmitting(bool transmitting);
    // From MR. Answers for any other channel than the one in use are ignored
    void memory_answer(int channel, std::string_view name);

    const Shown &shown() const { return shown_; }

private:
    void update();

    VfoState state_;
    bool transmitting_ = false;
    bool name_known_ = false;
    std::array<char, 9> name_ = {};
    Shown shown_;
};

}  // namespace radio
