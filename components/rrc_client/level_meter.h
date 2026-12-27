#pragma once

#include <atomic>
#include <cstdint>
#include <span>

#include "board_audio_format.h"

namespace rrc {

// Peak and RMS of the microphone over whole windows of a second, in dB below the full scale of a sample. A full scale
// sine reads 0 dBFS peak and -3 dBFS RMS. add() is for the audio task and costs a few integer operations a sample;
// read() is for any task.
class LevelMeter {
public:
    static constexpr uint32_t kWindowSamples = board_audio::kSampleRateHz;
    static constexpr float kFloorDb = -96.0f;  // Silence, and before the first window is whole

    struct Level {
        float peak_dbfs = kFloorDb;
        float rms_dbfs = kFloorDb;
    };

    void add(std::span<const int16_t> samples);
    Level read() const;  // The latest whole window

private:
    uint32_t peak_ = 0;
    uint64_t squares_ = 0;
    uint32_t count_ = 0;
    std::atomic<uint32_t> latest_{0};  // Peak and RMS in sample steps, read together
};

}  // namespace rrc
