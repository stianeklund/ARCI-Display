#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace rrc {

// Asks ID;, FA; and IF; in turn and checks the shape of what comes back, for the call test. One task only.
class CatProbe {
public:
    struct Counts {
        uint32_t asked = 0;
        uint32_t answered = 0;  // In the right shape
        uint32_t timeouts = 0;  // Nothing before the next question
        uint32_t bad = 0;       // Wrong shape, or "?;"
    };

    // The next question. The one before it has timed out if it has no answer
    std::string_view ask();
    // What the CAT link brings back, in any pieces. Messages nobody asked for are ignored
    void answer(std::span<const uint8_t> data);
    Counts counts() const { return counts_; }

private:
    static constexpr size_t kMaxMessage = 40;

    void message(std::string_view text);

    Counts counts_;
    size_t next_ = 0;
    int pending_ = -1;  // Of the question without an answer
    std::array<char, kMaxMessage> text_{};
    size_t length_ = 0;
    bool too_long_ = false;
};

}  // namespace rrc
