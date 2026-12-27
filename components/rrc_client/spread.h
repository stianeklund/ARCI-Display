#pragma once

#include <algorithm>
#include <cstdint>

namespace rrc {

// Count, smallest, mean and largest of a measured value
struct Spread {
    uint32_t count = 0;
    int32_t min = 0;
    int32_t max = 0;
    int64_t sum = 0;

    void add(int32_t value) { merge({.count = 1, .min = value, .max = value, .sum = value}); }

    void merge(const Spread &other) {
        if (other.count == 0) {
            return;
        }
        min = count == 0 ? other.min : std::min(min, other.min);
        max = count == 0 ? other.max : std::max(max, other.max);
        count += other.count;
        sum += other.sum;
    }

    int32_t avg() const { return count == 0 ? 0 : static_cast<int32_t>(sum / count); }
};

}  // namespace rrc
