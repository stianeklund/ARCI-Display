// The bands in the order of the strip, with the edges for their names on the screen.
#pragma once

#include <array>
#include <cstdint>

namespace radio {

struct Band {
    const char *name;
    uint32_t low_hz, high_hz;
    uint32_t start_hz;  // Where a band begins that is reached by its frequency
    int cat_number;     // P1 of BU, -1: the radio has no command for this band
};

inline constexpr std::array<Band, 11> kBands = {{
    {"160 m", 1'800'000, 2'000'000, 1'840'000, 0},
    {"80 m", 3'500'000, 3'800'000, 3'700'000, 1},
    {"60 m", 5'250'000, 5'450'000, 5'355'000, -1},
    {"40 m", 7'000'000, 7'200'000, 7'100'000, 2},
    {"30 m", 10'100'000, 10'150'000, 10'120'000, 3},
    {"20 m", 14'000'000, 14'350'000, 14'195'000, 4},
    {"17 m", 18'068'000, 18'168'000, 18'130'000, 5},
    {"15 m", 21'000'000, 21'450'000, 21'250'000, 6},
    {"12 m", 24'890'000, 24'990'000, 24'940'000, 7},
    {"10 m", 28'000'000, 29'700'000, 28'400'000, 8},
    {"6 m", 50'000'000, 54'000'000, 50'150'000, 9},
}};

// For the names on the screen: the place in kBands, -1 outside the bands
constexpr int band_index(uint32_t hz) {
    for (size_t i = 0; i < kBands.size(); i++) {
        if (hz >= kBands[i].low_hz && hz <= kBands[i].high_hz) return static_cast<int>(i);
    }
    return -1;
}

// The band that BU counts the radio to be in. Two are wider there, as they are outside Europe
constexpr int radio_band_index(uint32_t hz) {
    if (hz >= 3'500'000 && hz <= 4'000'000) return 1;
    if (hz >= 7'000'000 && hz <= 7'300'000) return 3;
    return band_index(hz);
}
static_assert(kBands[1].cat_number == 1 && kBands[3].cat_number == 2);

}  // namespace radio
