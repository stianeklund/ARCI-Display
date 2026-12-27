#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace rrc {

// The contacts that key
enum class KeyLine : uint8_t { kDot, kDash, kStraight };

constexpr size_t kKeyLines = 3;
constexpr uint8_t kAllLines = (1u << kKeyLines) - 1;

constexpr uint8_t line_bit(KeyLine line) {
    return static_cast<uint8_t>(1u << static_cast<uint8_t>(line));
}

// Edges seen by the pin interrupts and not yet taken by the engine task. The interrupt of a line that had an edge
// stays off until the engine arms it again, so a taken time is not overwritten while it is read.
class KeyLatch {
public:
    struct Edges {
        uint8_t lines = 0;   // line_bit() of each line with an edge
        uint8_t closed = 0;  // Of those, the lines that read closed in the interrupt
        std::array<uint32_t, kKeyLines> us{};  // Time of the first edge that read closed, for those
    };

    // From the interrupt. `closed` is what the pin reads there
    void record(KeyLine line, uint32_t now_us, bool closed) {
        uint32_t bits = line_bit(line);
        if (closed) {
            const uint32_t closed_bit = bits << kClosedShift;
            if ((pending_.load(std::memory_order_relaxed) & closed_bit) == 0) {
                us_[static_cast<size_t>(line)].store(now_us, std::memory_order_relaxed);
            }
            bits |= closed_bit;
        }
        pending_.fetch_or(bits, std::memory_order_release);
    }

    Edges take() {
        const uint32_t bits = pending_.exchange(0, std::memory_order_acquire);
        Edges edges;
        edges.lines = static_cast<uint8_t>(bits & kAllLines);
        edges.closed = static_cast<uint8_t>(bits >> kClosedShift);
        for (size_t i = 0; i < kKeyLines; ++i) {
            edges.us[i] = us_[i].load(std::memory_order_relaxed);
        }
        return edges;
    }

private:
    static constexpr uint32_t kClosedShift = 8;

    std::atomic<uint32_t> pending_{0};  // Both masks in one word, so they are taken together
    std::array<std::atomic<uint32_t>, kKeyLines> us_{};
};

}  // namespace rrc
