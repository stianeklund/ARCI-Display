#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace rrc {

// Fixed FIFO of bytes. One task only.
template <size_t N>
class ByteRing {
public:
    // Returns how many bytes fit
    size_t push(std::span<const uint8_t> data) {
        size_t taken = 0;
        while (taken < data.size() && count_ < N) {
            bytes_[(first_ + count_) % N] = data[taken++];
            ++count_;
        }
        return taken;
    }

    // The next byte, or -1
    int pop() {
        if (count_ == 0) {
            return -1;
        }
        const uint8_t byte = bytes_[first_];
        first_ = (first_ + 1) % N;
        --count_;
        return byte;
    }

    void clear() { count_ = 0; }
    bool empty() const { return count_ == 0; }
    size_t free() const { return N - count_; }

private:
    std::array<uint8_t, N> bytes_{};
    size_t first_ = 0;
    size_t count_ = 0;
};

}  // namespace rrc
