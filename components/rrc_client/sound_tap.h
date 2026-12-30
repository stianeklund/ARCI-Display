// The sound on its way past, for a reader that shows it. A ring with one writer, the audio task, and one reader,
// without locks. No ESP-IDF headers, so tests on the PC can use it.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "board_audio_format.h"
#include "rrc_client_sound.h"

namespace rrc {

class SoundTap {
public:
    static constexpr size_t kSamples = 4096;  // 85 ms. A power of 2: the positions run on over the end of their type

    // The reader. storage: kSamples in internal RAM, so that the audio task never waits for PSRAM. Kept for good
    bool has_storage() const { return ring_ != nullptr; }
    void set_storage(int16_t *storage) { ring_ = storage; }
    // From here on the blocks of this source come, and none from before
    void open(SoundSource source) {
        tail_.store(head_.load(std::memory_order_acquire), std::memory_order_release);
        state_.store(state_of(source), std::memory_order_release);
    }
    void close() { state_.store(kClosed, std::memory_order_release); }
    // The reader stops for a while: what no longer fits until its next read is not missed
    void rest() { resting_.store(true, std::memory_order_relaxed); }

    // Returns how many, at most max. After a pause that filled the ring the old sound is dropped instead, so that
    // what is read is current
    size_t read(int16_t *samples, size_t max) {
        const uint32_t at = tail_.load(std::memory_order_relaxed);
        const uint32_t waiting = head_.load(std::memory_order_acquire) - at;
        if (waiting > kSamples - board_audio::kBlockSamples) {
            if (!resting_.load(std::memory_order_relaxed)) {
                dropped_.fetch_add(waiting, std::memory_order_relaxed);
            }
            tail_.store(at + waiting, std::memory_order_release);
            resting_.store(false, std::memory_order_relaxed);  // After there is room again
            return 0;
        }
        resting_.store(false, std::memory_order_relaxed);
        const size_t count = std::min<size_t>(max, waiting);
        if (count == 0) {
            return 0;
        }
        const size_t index = at % kSamples;
        const size_t first = std::min(count, kSamples - index);
        std::memcpy(samples, ring_ + index, first * sizeof(int16_t));
        std::memcpy(samples + first, ring_, (count - first) * sizeof(int16_t));
        tail_.store(at + count, std::memory_order_release);
        return count;
    }

    // The audio task, with each block. goes_out: the microphone is being sent. Never waits: a block that does not fit
    // is dropped
    void write(const board_audio::Block &radio, const board_audio::Block &microphone, bool goes_out) {
        const uint8_t state = state_.load(std::memory_order_acquire);
        if (state == kClosed) {
            return;
        }
        const bool radio_wanted = state == state_of(SoundSource::kRadio);
        const board_audio::Block &block = radio_wanted ? radio : microphone;
        const uint32_t at = head_.load(std::memory_order_relaxed);
        if (kSamples - (at - tail_.load(std::memory_order_acquire)) < block.size()) {
            if (!resting_.load(std::memory_order_relaxed)) {
                dropped_.fetch_add(block.size(), std::memory_order_relaxed);
            }
            return;
        }
        const size_t index = at % kSamples;
        const size_t first = std::min(block.size(), kSamples - index);
        if (radio_wanted || goes_out) {
            std::memcpy(ring_ + index, block.data(), first * sizeof(int16_t));
            std::memcpy(ring_, block.data() + first, (block.size() - first) * sizeof(int16_t));
        } else {
            std::memset(ring_ + index, 0, first * sizeof(int16_t));
            std::memset(ring_, 0, (block.size() - first) * sizeof(int16_t));
        }
        head_.store(at + block.size(), std::memory_order_release);
    }

    // Samples that never reached a reader that was not resting, since start
    uint32_t dropped() const { return dropped_.load(std::memory_order_relaxed); }

private:
    static constexpr uint8_t kClosed = 0;
    static constexpr uint8_t state_of(SoundSource source) { return static_cast<uint8_t>(source) + 1; }

    int16_t *ring_ = nullptr;
    std::atomic<uint8_t> state_{kClosed};
    std::atomic<bool> resting_{false};
    std::atomic<uint32_t> head_{0};  // Samples written
    std::atomic<uint32_t> tail_{0};  // Samples read
    std::atomic<uint32_t> dropped_{0};
};

}  // namespace rrc
