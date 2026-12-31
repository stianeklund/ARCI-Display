// The dot product of the sound filters: dot() against a slow reference, and a model of the ESP32-P4's routine, which
// cannot run on the PC. With CONFIG_RRC_DOT_CHECK the board checks the routine itself.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <random>
#include <span>

#include "dot_product.h"
#include "unity.h"

void setUp() {}
void tearDown() {}

namespace {

constexpr size_t kBlock = 8;  // Samples in 16 bytes
constexpr size_t kMaxCount = 504;
constexpr size_t kCounts[] = {8, 16, 24, 48, 64, 72, 96, 144, kMaxCount};
constexpr unsigned kRounds = 300;

std::mt19937 generator(1);

alignas(rrc::kTapAlignment) std::array<int16_t, kMaxCount> taps;
alignas(rrc::kTapAlignment) std::array<int16_t, kMaxCount + 2 * kBlock> samples;

enum class Values { Any, Extremes, Lowest };

void fill(std::span<int16_t> out, Values values) {
    for (int16_t &value : out) {
        const uint32_t random = generator();
        value = values == Values::Any        ? static_cast<int16_t>(random)
                : values == Values::Extremes ? (random & 1 ? INT16_MAX : INT16_MIN)
                                             : INT16_MIN;
    }
}

// What 32 bits keep of the exact sum
int32_t reference(const int16_t *a, const int16_t *b, size_t count) {
    int64_t sum = 0;
    for (size_t i = 0; i < count; ++i) {
        sum += static_cast<int64_t>(a[i]) * b[i];
    }
    return static_cast<int32_t>(static_cast<uint32_t>(sum));
}

using Vector = std::array<int16_t, kBlock>;

// Memory as the routine reads it: whole blocks, the lower 4 address bits dropped. Each block must hold something of
// what the routine was given
struct Memory {
    uintptr_t first, last;  // Bytes

    Memory(const int16_t *data, size_t count)
        : first(reinterpret_cast<uintptr_t>(data)), last(reinterpret_cast<uintptr_t>(data + count) - 1) {}

    Vector load(uintptr_t address) const {
        address &= ~uintptr_t{15};
        TEST_ASSERT_TRUE_MESSAGE(address + 15 >= first && address <= last, "reads a block without samples");
        Vector block;
        std::memcpy(block.data(), reinterpret_cast<const void *>(address), sizeof(block));
        return block;
    }
};

// esp.src.q: 16 bytes out of two blocks, from this byte of the first on
Vector shifted(const Vector &low, const Vector &high, size_t bytes) {
    std::array<uint8_t, 32> both;
    std::memcpy(both.data(), low.data(), 16);
    std::memcpy(both.data() + 16, high.data(), 16);
    Vector out;
    std::memcpy(out.data(), both.data() + bytes, 16);
    return out;
}

// esp.vmulas.s16.xacc: 40 bits, which saturate
void accumulate(int64_t &xacc, const Vector &a, const Vector &b) {
    for (size_t i = 0; i < kBlock; ++i) {
        xacc += static_cast<int64_t>(a[i]) * b[i];
    }
    xacc = std::clamp(xacc, -(int64_t{1} << 39), (int64_t{1} << 39) - 1);
}

// dot_product_p4.S, step by step
int32_t model(const int16_t *tap, const int16_t *window, size_t count) {
    const Memory tap_memory(tap, count), window_memory(window, count);
    uintptr_t a0 = reinterpret_cast<uintptr_t>(tap);
    const uintptr_t a1 = reinterpret_cast<uintptr_t>(window);
    const size_t a2 = count * sizeof(int16_t);
    const uintptr_t a3 = (a1 + a2 - 1) & ~uintptr_t{15};
    uintptr_t a4 = a1 & ~uintptr_t{15};
    const size_t shift = a1 & 15;
    size_t a5 = a2 / 16 - 1;
    int64_t xacc = 0;
    Vector q0 = window_memory.load(a4);
    a4 += 16;
    Vector q2 = tap_memory.load(a0);
    a0 += 16;
    for (; a5 != 0; --a5) {
        const Vector q1 = window_memory.load(a4);
        a4 += 16;
        const Vector q3 = shifted(q0, q1, shift);
        q0 = q1;
        accumulate(xacc, q2, q3);
        q2 = tap_memory.load(a0);
        a0 += 16;
    }
    accumulate(xacc, q2, shifted(q0, window_memory.load(a3), shift));
    return static_cast<int32_t>(static_cast<uint32_t>(xacc));
}

template <typename Check>
void for_all_windows(Check check) {
    for (const Values values : {Values::Any, Values::Extremes, Values::Lowest}) {
        for (unsigned round = 0; round < kRounds; ++round) {
            fill(taps, values);
            fill(samples, values);
            for (const size_t count : kCounts) {
                for (size_t start = 0; start < kBlock; ++start) {
                    check(taps.data(), samples.data() + start, count);
                }
            }
        }
    }
}

void dot_is_the_sum_of_the_products() {
    for_all_windows([](const int16_t *tap, const int16_t *window, size_t count) {
        const int32_t expected = reference(tap, window, count);
        TEST_ASSERT_EQUAL_INT32(expected, rrc::dot(tap, window, count));
        TEST_ASSERT_EQUAL_INT32(expected, rrc::dot_plain(tap, window, count));
    });
}

void the_vector_routine_gives_the_same() {
    for_all_windows([](const int16_t *tap, const int16_t *window, size_t count) {
        TEST_ASSERT_EQUAL_INT32(rrc::dot_plain(tap, window, count), model(tap, window, count));
    });
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(dot_is_the_sum_of_the_products);
    RUN_TEST(the_vector_routine_gives_the_same);
    return UNITY_END();
}
