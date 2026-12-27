#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace rrc {

// Receive only: takes out of the CAT stream to the radio what would make a TS-590 or TS-480 transmit. A command goes
// on only as a whole, after its ';', and only if it was judged:
//
//   TX        every form (send, data send, tune carrier)
//   KY        CW from text; KY; and KY0; (stop) pass
//   PB        message playback; PB; and PB0; (stop) pass
//   CA        CW tune; CA; and CA0; pass
//   AC        antenna tuner; AC; and ACxx0; (stop) pass
//   VX        VOX, in CW break-in; VX; and VX0; pass
//   EX076     DATA VOX; reading it and setting it off pass
//
// Also dropped: whatever does not start with two letters, or has no end within kMaxLength.
class CatGuard {
public:
    static constexpr size_t kMaxLength = 64;  // Longer than any command of the radio

    // Takes one byte. Returns the command that this byte completes, if it may go to the radio, else nothing.
    // It is valid until the next call.
    std::span<const uint8_t> take(uint8_t byte);

    uint32_t dropped() const { return dropped_; }
    const char *last_dropped() const { return last_dropped_.data(); }  // Its two letters, or "??"

private:
    std::array<uint8_t, kMaxLength> command_{};
    size_t length_ = 0;
    bool too_long_ = false;
    uint32_t dropped_ = 0;
    std::array<char, 3> last_dropped_{};
};

}  // namespace rrc
