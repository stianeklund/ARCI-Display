// Power and SWR of the last transmission, from the samples of its meters.
#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "meter_ballistics.h"

namespace radio {

class LastTransmission {
public:
    static constexpr uint32_t kSteadyMs = 150;  // An SWR that stood this long is one of the transmission
    static constexpr int kNone = -1;
    struct Result {
        int power = 0;    // Dots, the highest
        int swr = kNone;  // Dots
    };

    void set_transmit(bool transmit, uint32_t now_ms);
    void set_tuning(bool tuning, uint32_t now_ms);  // The antenna tuner runs
    // Power and SWR. Of those on receive only the SWR is remembered, for a transmission that gets none
    void sample(Reading reading, int dots, uint32_t now_ms);

    // Empty before the first transmission with power
    const std::optional<Result> &result() const { return result_; }

private:
    struct Collected {
        int power = 0;
        int highest = kNone;  // Of the SWR
        int steady = kNone;   // The highest that stood
        int tuned = kNone;    // The latest that stood and was not 0
    };
    void take_standing(uint32_t now_ms);

    Collected collected_;
    int power_ = 0, swr_ = kNone;  // As the meters have them now
    int heard_swr_ = kNone;  // The latest, also on receive
    uint32_t swr_since_ = 0;
    bool transmit_ = false, tuning_ = false;
    std::optional<Result> result_;
};

// The values in words, by the figures of the meters. These have 30 steps, so the words claim no more
using MeterWords = std::array<char, 8>;
MeterWords power_words(int dots);  // "95 W"
MeterWords swr_words(int dots);    // "1.2" or ">3". A dash for LastTransmission::kNone

}  // namespace radio
