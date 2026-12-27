#pragma once

#include <cstdint>
#include <optional>
#include <utility>

#include "board_audio_format.h"

namespace rrc {

// Delay from a closing contact to its sidetone, heard by the board's own microphone.
//
// The result runs from the interrupt of the closing edge to the first microphone sample clearly above the noise.
// It includes the keyer, the queued blocks, the FIFOs of I2S and DMA, both filters of the codec, a little air and
// the start of the tone's 5 ms fade-in, and it is read in whole blocks, so it is an upper bound for the sound itself.
//
// Times are the low 32 bits of a microsecond clock. Only differences are used.
class DelayMeter {
public:
    static constexpr uint32_t kQuietBlocks = 300'000 / board_audio::kBlockUs;  // 300 ms of silence before an edge
    static constexpr int32_t kToneStartLimitUs = 20'000;  // Later than this, the contact did not start the tone
    static constexpr int32_t kMaxDelayUs = 50'000;  // A sound later than this is not the tone
    static constexpr int32_t kGiveUpUs = 100'000;   // Listens longer, to tell a late sound from none
    // A written block waits for the block being played, so a sound earlier than this is not the tone
    static constexpr int32_t kEarliestSoundUs = board_audio::kBlockUs;
    static constexpr int32_t kMinThreshold = 100;  // Of 32767. A dot at the microphone reaches a few hundred
    static constexpr int32_t kThresholdOverFloor = 4;

    // Why a tone gave no result
    struct Rejected {
        uint32_t too_early = 0;  // Loud before the tone can have been played
        uint32_t too_late = 0;   // Loud only after kMaxDelayUs
        uint32_t not_heard = 0;  // Never over the threshold
    };

    // True if a closing edge may be measured now
    bool quiet() const { return state_ == State::kIdle && silent_blocks_ >= kQuietBlocks; }

    // A contact closed. Call only after quiet()
    void edge(uint32_t edge_us);

    // A block was handed to the speaker. Returns the delay from the edge when this is the first one with sound
    std::optional<uint32_t> speaker(uint32_t now_us, bool silent);

    // A block from the microphone that ended at `end_us` or before. Returns the delay from the edge to the sound
    std::optional<uint32_t> microphone(uint32_t end_us, const board_audio::Block &block);

    const Rejected &rejected() const { return rejected_; }
    // Highest microphone level while the speaker had sound, since the last call
    int32_t take_tone_peak() { return std::exchange(tone_peak_, 0); }
    int32_t noise_floor() const { return floor_; }
    int32_t threshold() const;

private:
    enum class State : uint8_t { kIdle, kWaitingForTone, kWaitingForSound };

    State state_ = State::kIdle;
    uint32_t edge_us_ = 0;
    uint32_t handover_us_ = 0;
    uint32_t silent_blocks_ = 0;
    Rejected rejected_;
    bool sounding_ = false;  // The last speaker block had sound
    int32_t tone_peak_ = 0;
    int32_t floor_ = 0;  // Usual peak of a quiet microphone block
};

}  // namespace rrc
