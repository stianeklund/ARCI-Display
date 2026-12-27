#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Sound format of board_audio. No ESP-IDF headers, so tests on the PC can use it.
namespace board_audio {

constexpr uint32_t kSampleRateHz = 8000;
constexpr size_t kBlockSamples = 16;  // 2 ms: one DMA buffer
constexpr uint32_t kSampleUs = 1'000'000 / kSampleRateHz;
constexpr uint32_t kBlockUs = kBlockSamples * kSampleUs;

using Block = std::array<int16_t, kBlockSamples>;  // Mono

}  // namespace board_audio
