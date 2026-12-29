#pragma once

#include <cstddef>
#include <cstdint>

// No ESP-IDF headers, so tests on the PC can use it.
namespace usb_audio {

// Decides for each block whether to take it from the queue or to give silence. After the start, and after the queue
// has run empty, it waits for the target fill, so that the next late packet does not leave a gap again.
class Priming {
public:
    explicit constexpr Priming(size_t target_bytes) : target_(target_bytes) {}

    // The stream opened
    void reset() {
        playing_ = false;
        started_ = false;
        missed_ = 0;
    }

    // True: read the block now
    bool take(size_t available, size_t needed) {
        if (playing_) {
            playing_ = available >= needed;
        } else {
            playing_ = available >= target_ && available >= needed;
        }
        if (playing_) {
            started_ = true;
        } else if (started_) {
            ++missed_;
        }
        return playing_;
    }

    // Blocks of silence since the first block was read
    uint32_t missed() const { return missed_; }

private:
    size_t target_;
    uint32_t missed_ = 0;
    bool playing_ = false;
    bool started_ = false;
};

}  // namespace usb_audio
