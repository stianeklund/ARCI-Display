#pragma once

#include <algorithm>
#include <cstdint>

// Arithmetic of the load meter (load_test.h). No ESP-IDF headers, so tests on the PC can use it.
namespace rrc {

// Iterations of a loop that take `wanted_us`, from the cycles that `iterations` of it took
constexpr uint32_t loop_iterations(uint32_t iterations, uint32_t cycles, uint32_t cycles_per_us, uint32_t wanted_us) {
    return cycles == 0 ? 0
                       : static_cast<uint32_t>(uint64_t{iterations} * cycles_per_us * wanted_us / cycles);
}

// The part of `real_us` that was not the loop's, in per mille, rounded
constexpr uint32_t load_per_mille(uint32_t ideal_us, uint32_t real_us) {
    if (real_us <= ideal_us) {
        return 0;
    }
    return static_cast<uint32_t>((uint64_t{real_us - ideal_us} * 1000 + real_us / 2) / real_us);
}

class LoadSummary {
public:
    struct Result {
        uint32_t mean = 0;
        uint32_t max = 0;
    };

    void add(uint32_t load) {
        sum_ += load;
        max_ = std::max(max_, load);
        ++count_;
    }
    uint32_t count() const { return count_; }
    // Of the samples since the last take()
    Result take() {
        const Result result = {.mean = count_ == 0 ? 0 : (sum_ + count_ / 2) / count_, .max = max_};
        *this = {};
        return result;
    }

private:
    uint32_t sum_ = 0;
    uint32_t max_ = 0;
    uint32_t count_ = 0;
};

}  // namespace rrc
