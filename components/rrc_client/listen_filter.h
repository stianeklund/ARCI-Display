// The listening filter: a band-pass in the sound of the speaker and of the PC, so that the radio's own filter can stay
// wide open for the waterfall while the operator hears a part of it. No ESP-IDF headers, no allocation: tests on the PC
// use it.
//
// A band-pass between the two edges as a chain of state-variable sections. These keep their precision in float at low
// frequencies, and no change of g and k can make them unstable. IIR, because an operator notices delay sooner than
// phase.
// - Up to high = 3 * low (CW) a Butterworth band-pass of order 5 (10 poles), because ringing matters there: the edges
//   are 3 dB down, at most 1 dB over the inner 80 %, more than 40 dB one octave outside the edges.
// - Wider (voice) an elliptic high-pass of order 4 and an elliptic low-pass of order 8, steep, so that a station beside
//   the voice stays out: within 0.5 dB from edge to edge; above the high edge 30 dB down 10 % out and 55 dB from
//   20 % out; below the low edge, where ringing would last longer, 30 dB from two thirds of it down.
//
// set() and off() compute in the caller's task and hand over without the audio task ever waiting. While sound plays,
// g, k and the gain glide to their new values; a change of the number of sections (on, off, narrow to wide) starts a
// second filter and fades over to it. What a section puts out of its state does not move with the edges.
//
// The filter runs once for the speaker and the PC, at full scale, before the speaker's volume. Each of the two hears it
// or the sound as it was, and fades over in 10 ms when that changes. While neither hears it, it does not run; then it
// starts from silence again, unheard until its sound has built up (20 ms).
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>

#include "gain_ramp.h"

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
    // Who hears the filter. Any task. As at start: the speaker alone
    void set_outputs(bool speaker, bool pc);

    // The audio task: the filter alone, sound at the codec's rate, in place. Off, the samples stay as they are
    void process(std::span<int16_t> sound);
    // The audio task, for each block. `speaker` holds the radio's sound at full scale and gets what the speaker plays,
    // at `volume`. `pc`, at least as long, gets what the PC hears. Both as set_outputs() says
    void play(std::span<int16_t> speaker, std::span<int16_t> pc, GainRamp volume);

private:
    static constexpr size_t kMaxSections = 6;
    static constexpr size_t kPiece = 16;  // Samples from one step of a glide to the next
    static constexpr unsigned kHalvings = 6;
    static constexpr unsigned kGlideSteps = 1u << kHalvings;  // 21 ms, as far apart as a knob's changes may be
    static constexpr uint32_t kSettleSamples = 960;  // 20 ms: a new filter runs unheard while its sound builds up
    static constexpr uint32_t kFadeSamples = 480;    // 10 ms
    // Of the outputs, for heard_ and share_
    static constexpr size_t kSpeaker = 0, kPc = 1, kOutputs = 2;

    // What a section is: tan(pi * frequency / rate), 1 / Q, the gain before it, and how much it puts out of its input,
    // band-pass and low-pass. By default the band-pass alone
    struct Shape {
        float g = 0, k = 0, gain = 0;
        std::array<float, 3> mix{0, 1, 0};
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
            float step(float sample);  // Changes the state alone
            void keep(const Section &played);  // Its state
        };

        std::array<Section, kMaxSections> sections_{};
        Design target_;
        unsigned steps_ = 0;  // Left of the glide
    };

    static Design design(uint16_t low_hz, uint16_t high_hz);
    void publish(const Design &design);
    void take();     // The newest design that was published
    bool idle() const;  // Off, and nothing on its way: the sound is what went in
    void apply();
    void restart();  // From silence, with the newest design
    void run(std::span<const int16_t> sound, std::span<float> filtered);  // At most kPiece samples
    void end_fade();
    bool steady(uint8_t heard) const;  // Each output has what it wants, so no share changes

    // The hand-over: of three designs one is being written, one is being read, and the third changes hands
    static constexpr uint32_t kFresh = 4;  // In shared_: not yet taken
    std::mutex writers_;                   // Among the callers. The audio task never takes it
    std::array<Design, 3> designs_{};
    std::atomic<uint32_t> shared_{1};
    uint32_t writing_ = 0;  // Under writers_
    std::atomic<uint8_t> heard_{1u << kSpeaker};  // A bit for each output that hears the filter

    // Audio task
    uint32_t reading_ = 2;
    bool changed_ = false;  // designs_[reading_] is not in force yet
    std::array<Filter, 2> filters_{};
    size_t active_ = 0;
    bool fading_ = false;  // To the other one of filters_
    uint32_t faded_ = 0;   // Samples since it started
    uint32_t settle_ = 0;  // Of them before it is heard
    // Of play()
    std::array<int32_t, kOutputs> share_{};  // Of the filtered sound in each output, 0 to kFadeSamples
    uint32_t warm_ = kSettleSamples;         // Samples since restart(), up to kSettleSamples
    bool current_ = true;                    // The filter has had all the sound until now
};

}  // namespace rrc
