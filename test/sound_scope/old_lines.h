// The lines of a fixed run of made-up sound, as one number. All integers, and the samples stand in for the spectrum in
// place of an FFT, so it is the same on any PC. It uses only what Spectrum had before there were settings, so that the
// number was taken with that code.
#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "spectrum.h"

namespace old_lines {

inline int no_transform(void *, int16_t *, size_t, int exponent) { return exponent; }

struct Input {
    uint32_t state = 2463534242u;
    uint32_t at = 0;

    int32_t random(int32_t most) {  // -most to most
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<int32_t>(state % static_cast<uint32_t>(2 * most + 1)) - most;
    }
    // Noise, a steady tone, and a second one that comes and goes
    int16_t next(int32_t noise) {
        ++at;
        const int32_t first = static_cast<int32_t>(at % 48 < 24 ? at % 48 : 48 - at % 48) * 200 - 2400;
        const int32_t second = (at / 9000) % 2 && at % 20 < 10 ? 3000 : 0;
        return static_cast<int16_t>(random(noise) + random(noise) + first + second);
    }
};

// None of the scales begins at 0 Hz: what is drawn at bins 0 and 1 is not the sound there any more
template <class Spectrum>
uint64_t hash(Spectrum &spectrum) {
    static std::array<int16_t, sound_scope::kFinePoints> fft;
    spectrum.init(fft.data(), no_transform, nullptr);
    Input input;
    uint64_t result = 14695981039346656037ull;  // FNV-1a
    std::array<int16_t, 480> sound;
    const auto run = [&](int32_t noise, int blocks) {  // 10 ms each
        for (int block = 0; block < blocks; ++block) {
            for (int16_t &sample : sound) {
                sample = noise < 0 ? 0 : input.next(noise);
            }
            std::span<const int16_t> left = sound;
            while (spectrum.feed(left)) {
                for (size_t k = 0; k < sound_scope::kBins; ++k) {
                    result = (result ^ spectrum.line()[k]) * 1099511628211ull;
                }
            }
        }
    };
    for (const auto &[low, high] : {std::array{24, 3600}, std::array{430, 970}, std::array{96, 2904}}) {
        spectrum.set_scale(low, high);
        spectrum.set_source(sound_scope::Source::Radio);
        run(900, 200);
        run(1200, 100);  // A little more noise: followed slowly
        run(-1, 30);     // Digital silence
        run(900, 100);
        spectrum.set_source(sound_scope::Source::Sent);
        run(60, 100);
        spectrum.set_source(sound_scope::Source::Radio);
        run(900, 100);
    }
    return result;
}

}  // namespace old_lines
