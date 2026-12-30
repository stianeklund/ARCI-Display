// The listening filter: a band-pass in the sound of the speaker, so that the radio's own filter can stay wide open for
// the waterfall while the operator hears a part of it. No ESP-IDF headers, no allocation: tests on the PC use it.
//
// A Butterworth band-pass between the two edges, which are 3 dB down, as a chain of state-variable sections. These
// keep their precision in float at low frequencies, and no change of g and k can make them unstable. IIR, because an
// operator notices delay sooner than phase. Up to high = 3 * low the order is 5 (10 poles, ringing matters there), for
// wider filters 7: either way at most 1 dB down over the inner 80 % and more than 40 dB one octave outside the edges.
//
// set() and off() compute in the caller's task and hand over without the audio task ever waiting. While sound plays,
// g, k and the gain glide to their new values; a change of the number of sections (on, off, narrow to wide) starts a
// second filter and fades over to it.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>

namespace rrc {

class ListenFilter {
public:
    static constexpr uint16_t kMinHz = 50;
    static constexpr uint16_t kMaxHz = 5000;
    static constexpr uint16_t kMinWidthHz = 50;

    static constexpr bool valid(uint16_t low_hz, uint16_t high_hz) {
        return low_hz >= kMinHz && high_hz <= kMaxHz && high_hz >= low_hz + kMinWidthHz;
    }

    // Any task but the audio task. It starts off
    bool set(uint16_t low_hz, uint16_t high_hz);  // False, and no change, for edges that are not valid()
    void off();

    // The audio task: sound at the codec's rate, in place. Off, the samples stay as they are, to the bit
    void process(std::span<int16_t> sound);

private:
    static constexpr size_t kMaxSections = 7;
    static constexpr size_t kPiece = 16;  // Samples from one step of a glide to the next
    static constexpr unsigned kHalvings = 6;
    static constexpr unsigned kGlideSteps = 1u << kHalvings;  // 21 ms, as far apart as a knob's changes may be
    static constexpr uint32_t kSettleSamples = 960;  // 20 ms: a new filter runs unheard while its sound builds up
    static constexpr uint32_t kFadeSamples = 480;    // 10 ms

    // What a section is: tan(pi * frequency / rate), 1 / Q and the gain before it
    struct Shape {
        float g = 0, k = 0, gain = 0;
    };
    struct Design {
        std::array<Shape, kMaxSections> shapes{};
        uint8_t sections = 0;  // 0: off
    };

    // A design that plays
    class Filter {
    public:
        void start(const Design &design);     // From silence
        void glide_to(const Design &design);  // With as many sections
        void run(std::span<float> sound);     // One step of the glide, then the sound, at most kPiece samples
        uint8_t sections() const { return target_.sections; }

    private:
        struct Section {
            Shape now, ratio;          // ratio: from one step of the glide to the next
            float a1 = 0, a2 = 0, a3 = 0;  // Of now.g and now.k
            float s1 = 0, s2 = 0;      // The state

            void derive();
        };

        std::array<Section, kMaxSections> sections_{};
        Design target_;
        unsigned steps_ = 0;  // Left of the glide
    };

    static Design design(uint16_t low_hz, uint16_t high_hz);
    void publish(const Design &design);
    void apply();

    // The hand-over: of three designs one is being written, one is being read, and the third changes hands
    static constexpr uint32_t kFresh = 4;  // In shared_: not yet taken
    std::mutex writers_;                   // Among the callers. The audio task never takes it
    std::array<Design, 3> designs_{};
    std::atomic<uint32_t> shared_{1};
    uint32_t writing_ = 0;  // Under writers_

    // Audio task
    uint32_t reading_ = 2;
    bool changed_ = false;  // designs_[reading_] is not in force yet
    std::array<Filter, 2> filters_{};
    size_t active_ = 0;
    bool fading_ = false;  // To the other one of filters_
    uint32_t faded_ = 0;   // Samples since it started
    uint32_t settle_ = 0;  // Of them before it is heard
};

}  // namespace rrc
