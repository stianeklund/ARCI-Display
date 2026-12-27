#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace rrc {

// What the CAT PTT of the display asks for
enum class CatPtt : uint8_t { kNone, kRequest, kRelease };

// One byte judged: nothing, or what the command that it completes comes to
struct CatJudgement {
    std::span<const uint8_t> forward{};  // The command, if it may go to the radio. Valid until the next byte
    CatPtt ptt = CatPtt::kNone;
    const char *dropped = nullptr;  // Its two letters, or "??", if it was taken out. Valid until the next byte
};

// Judges the CAT stream to the radio. Nothing that the release rules of the PTT cannot end may reach a TS-590 or
// TS-480, so no command that makes it transmit does. A command goes on only as a whole, after its ';':
//
//   TX; TX0;  never to the radio: a request for PTT, which the client keys itself
//   RX        releases that request, and goes on
//   TX        every other form (data send, tune carrier)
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

    CatJudgement take(uint8_t byte);

private:
    std::array<uint8_t, kMaxLength> command_{};
    size_t length_ = 0;
    bool too_long_ = false;
    std::array<char, 3> name_{};  // Of the latest command
};

}  // namespace rrc
