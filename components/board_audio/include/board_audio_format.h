#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Sound format of board_audio. No ESP-IDF headers, so tests on the PC can use it.
namespace board_audio {

// Fixed: a call at a lower rate is converted, the codec is not set up anew
constexpr uint32_t kSampleRateHz = 48000;
constexpr size_t kBlockSamples = 96;  // 2 ms: one DMA buffer

// How long samples last, rounded down
constexpr uint32_t samples_us(size_t samples) {
    return static_cast<uint32_t>(samples * uint64_t{1'000'000} / kSampleRateHz);
}
constexpr uint32_t kBlockUs = samples_us(kBlockSamples);
static_assert(kBlockUs == 2000);

using Block = std::array<int16_t, kBlockSamples>;  // Mono

}  // namespace board_audio
