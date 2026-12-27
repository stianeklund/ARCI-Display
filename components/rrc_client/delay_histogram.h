#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace rrc {

// Delays in 1 ms bins, for a median: a few wrong measurements do not move it, as they move the mean
class DelayHistogram {
public:
    static constexpr size_t kBins = 64;  // The last one also takes everything longer

    void add(int32_t us) { ++bins_[static_cast<size_t>(std::clamp<int32_t>(us / 1000, 0, kBins - 1))]; }

    void merge(const DelayHistogram &other) {
        for (size_t i = 0; i < kBins; ++i) {
            bins_[i] += other.bins_[i];
        }
    }

    // Start in ms of the bin with the middle value, the lower one of two. Nothing without a value
    std::optional<uint32_t> median_ms() const {
        uint32_t count = 0;
        for (const uint32_t bin : bins_) {
            count += bin;
        }
        uint32_t seen = 0;
        for (size_t i = 0; i < kBins; ++i) {
            seen += bins_[i];
            if (seen != 0 && seen >= (count + 1) / 2) {
                return static_cast<uint32_t>(i);
            }
        }
        return std::nullopt;
    }

private:
    std::array<uint32_t, kBins> bins_{};
};

}  // namespace rrc
