// The FFT for the tests on the PC.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "spectrum.h"

// A real FFT as dl_fft hands it out: packed, in int16 with an exponent
inline int transform(void *, int16_t *data, int exponent) {
    constexpr size_t n = sound_scope::kFftPoints;
    constexpr double pi = std::numbers::pi;
    static std::array<double, n> re, im;
    for (size_t i = 0, j = 0; i < n; ++i) {
        re[j] = data[i];
        im[j] = 0;
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j |= bit;
    }
    for (size_t half = 1; half < n; half *= 2) {
        for (size_t at = 0; at < n; at += 2 * half) {
            for (size_t k = 0; k < half; ++k) {
                const double c = std::cos(pi * k / half), s = -std::sin(pi * k / half);
                const double tr = re[at + half + k] * c - im[at + half + k] * s;
                const double ti = re[at + half + k] * s + im[at + half + k] * c;
                re[at + half + k] = re[at + k] - tr;
                im[at + half + k] = im[at + k] - ti;
                re[at + k] += tr;
                im[at + k] += ti;
            }
        }
    }
    double largest = 1;
    for (size_t k = 0; k <= n / 2; ++k) {
        largest = std::max({largest, std::fabs(re[k]), std::fabs(im[k])});
    }
    int shift = 0;
    while (largest / std::ldexp(1.0, shift) > 32767) {
        ++shift;
    }
    const auto scaled = [shift](double v) { return static_cast<int16_t>(std::lround(std::ldexp(v, -shift))); };
    data[0] = scaled(re[0]);
    data[1] = scaled(re[n / 2]);
    for (size_t k = 1; k < n / 2; ++k) {
        data[2 * k] = scaled(re[k]);
        data[2 * k + 1] = scaled(im[k]);
    }
    return exponent + shift;
}
