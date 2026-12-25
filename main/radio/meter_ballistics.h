// The movement of the meters: S on receive, power, ALC, COMP and SWR on transmit.
#pragma once

#include <cstddef>
#include <cstdint>

namespace radio {

// Which meter a sample is for. SM is Signal on receive and Power on transmit
enum class Reading : uint8_t { Signal, Power, Swr, Compression, Alc };

class MeterBallistics {
public:
    // Call tick() at this interval: the speeds of the bars are counted in ticks
    static constexpr uint32_t kTickMs = 33;
    static constexpr int kFullScale = 30;  // Dots
    // All bars together. With one large meter more is too much to draw in one frame
    static constexpr int kMostDotsInTick = 40;
    static constexpr int kMostDotsWhenBusy = 12;

    struct Options {
        bool smoothing = true;  // Of the S meter
        bool peak_hold = false;
        bool pep = true;  // On transmit the peak mark shows the highest sample, not the highest bar
        uint32_t peak_interval_ms = 100;  // For each dot the mark falls, 10 to 1000
    };
    // Fractions of each bar, for the meters of the main screen. A peak of 0 is not shown
    struct Fractions {
        float signal = 0, signal_peak = 0;
        float power = 0, power_peak = 0;
        float alc = 0, compression = 0, swr = 0;
        bool high_swr = false;
    };
    struct Dots {
        int signal_or_power = 0, peak = 0;
        int alc = 0, compression = 0, swr = 0;
    };

    void set_options(const Options &options);
    // A change starts every meter from zero
    void set_transmit(bool transmit);
    // Samples for the other side, receive or transmit, are ignored. A value stays until the next one:
    // ARCI sends a meter only when it changes
    void sample(Reading reading, int dots);
    void clear();
    // Something else on the screen moves too. A long way of a bar then takes some ticks
    void set_busy(bool busy) { most_dots_ = busy ? kMostDotsWhenBusy : kMostDotsInTick; }

    void tick(uint32_t now_ms);
    // Nothing moves: no tick is needed until the next call of one of the functions above
    bool idle() const { return idle_; }

    Fractions fractions() const;
    Dots dots() const;

private:
    struct Speed {
        int rise, fall;  // Part of the distance for each tick, in 1/256
    };
    struct Bar {
        int sample = 0;   // Dots
        int highest = 0;  // Since the last tick
        int level = 0;    // Dots, in 1/256

        void set(int dots);
        void step(Speed speed);
        bool resting() const { return level == sample * 256; }
        int dots() const { return (level + 128) / 256; }
        float fraction() const { return static_cast<float>(level) / (256 * kFullScale); }
    };

    void step_bars();
    void step_peak(int highest_power, uint32_t now_ms);
    void step_high_swr(int highest_swr, uint32_t now_ms);

    Options options_;
    Bar main_, alc_, compression_, swr_;  // main_ is S or power
    size_t first_bar_ = 0;  // The one that waited
    int most_dots_ = kMostDotsInTick;
    int peak_ = 0;
    uint32_t peak_since_ = 0;
    uint32_t high_swr_at_ = 0;
    bool high_swr_ = false;
    bool transmit_ = false;
    bool idle_ = false;  // The first tick draws the empty meters
};

}  // namespace radio
