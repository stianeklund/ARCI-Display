#pragma once

#include <cstddef>
#include <cstdint>

// The sum of the products of 16-bit samples, where the sound filters spend their time. The vector unit (PIE) of the
// ESP32-P4 does it, plain C++ elsewhere, with the same result to the last bit. No ESP-IDF headers, so tests on the PC
// can use it.
namespace rrc {

inline constexpr size_t kTapAlignment = 16;  // Bytes, what the vector unit loads at once

// count: a multiple of 4. A sum beyond 32 bits wraps around
inline int32_t dot_plain(const int16_t *taps, const int16_t *window, size_t count) {
    uint32_t sum = 0;
    for (const int16_t *end = taps + count; taps != end; taps += 4, window += 4) {
        sum += static_cast<uint32_t>(taps[0] * window[0]) + static_cast<uint32_t>(taps[1] * window[1]) +
               static_cast<uint32_t>(taps[2] * window[2]) + static_cast<uint32_t>(taps[3] * window[3]);
    }
    return static_cast<int32_t>(sum);
}

#ifdef __riscv_xespv  // The compiler's flag for the vector unit
// dot_product_p4.S. taps must be aligned to kTapAlignment, or the result is wrong
extern "C" int32_t rrc_dot_vector(const int16_t *taps, const int16_t *window, size_t count);
#endif

// count: a multiple of 8, from 8 to 504. The window may start anywhere. Taps that are not aligned to kTapAlignment
// only make it slower. Not from an interrupt
inline int32_t dot(const int16_t *taps, const int16_t *window, size_t count) {
#ifdef __riscv_xespv
    if (reinterpret_cast<uintptr_t>(taps) % kTapAlignment == 0) {
        return rrc_dot_vector(taps, window, count);
    }
#endif
    return dot_plain(taps, window, count);
}

}  // namespace rrc
