#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace rrc {

// The audio mute that ARCI set with RRM1;. The radio unit forgets it with each new call, so after a call that the
// client made by itself it is asked for again.
class MuteMemory {
public:
    static constexpr int kAttempts = 5;  // The request may get lost

    void from_display(std::span<const uint8_t> cat);  // RRM0; takes the mute back, answered or not
    void from_unit(std::span<const uint8_t> cat);     // RRMxy; says whether the unit is muted
    void restore();  // A new call: if it was muted, it is to be asked for again
    // True when RRM1; is to be sent (again) now
    bool ask_again();
    void forget();  // The user's own connect or disconnect starts afresh
    bool muted() const { return muted_; }

private:
    // One CAT message at a time, as far as it can still be an RRM
    struct Message {
        std::array<char, 7> text{};  // "RRMxy;" and one more, to tell a longer message apart
        size_t length = 0;
        bool take(uint8_t byte);  // True at the end of a message
    };

    Message display_;
    Message unit_;
    bool muted_ = false;
    int attempts_left_ = 0;
};

}  // namespace rrc
