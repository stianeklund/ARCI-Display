#include "last_transmission.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <span>

#include "main_screen/meter_figures.h"

namespace radio {
namespace {

// Between two figures of a scale the value goes evenly. Empty past the last figure
std::optional<float> on_scale(std::span<const ui::MeterMark> marks, ui::MeterMark below, int dots) {
    const float at = static_cast<float>(dots) / MeterBallistics::kFullScale;
    if (at <= below.at) return std::strtof(below.text, nullptr);
    for (const ui::MeterMark &above : marks) {
        if (above.text == nullptr) break;
        if (at <= above.at) {
            const float low = std::strtof(below.text, nullptr), high = std::strtof(above.text, nullptr);
            return low + (high - low) * (at - below.at) / (above.at - below.at);
        }
        if (above.at > below.at) below = above;
    }
    return {};
}

}  // namespace

void LastTransmission::set_transmit(bool transmit, uint32_t now_ms) {
    if (transmit == transmit_) return;
    transmit_ = transmit;
    if (transmit) {
        collected_ = {};
        power_ = 0;
        swr_ = kNone;
        return;
    }
    take_standing(now_ms);
    if (collected_.power == 0) return;  // Nothing was sent: the former one stays
    // ARCI sends a meter only when it changes: without a sample the SWR is still the one it sent last
    const int unchanged = heard_swr_ > 0 ? heard_swr_ : kNone;
    const int swr = collected_.highest == kNone  ? unchanged
                    : tuning_                    ? collected_.tuned
                    : collected_.steady != kNone ? collected_.steady
                                                 : collected_.highest;
    result_ = {.power = collected_.power, .swr = swr};
}

// The start of a tuner run always has a high SWR: when it ends, only what the meters then show stays
void LastTransmission::set_tuning(bool tuning, uint32_t now_ms) {
    if (tuning == tuning_) return;
    tuning_ = tuning;
    if (tuning || !transmit_) return;
    collected_ = {.power = power_, .highest = swr_};
    swr_since_ = now_ms;
}

void LastTransmission::sample(Reading reading, int dots, uint32_t now_ms) {
    dots = std::clamp(dots, 0, MeterBallistics::kFullScale);
    if (reading == Reading::Swr) heard_swr_ = dots;
    if (!transmit_) return;
    if (reading == Reading::Power) {
        power_ = dots;
        collected_.power = std::max(collected_.power, dots);
    } else if (reading == Reading::Swr && dots != swr_) {  // The same again stands on
        take_standing(now_ms);
        swr_ = dots;
        swr_since_ = now_ms;
        collected_.highest = std::max(collected_.highest, dots);
    }
}

void LastTransmission::take_standing(uint32_t now_ms) {
    if (swr_ == kNone || now_ms - swr_since_ < kSteadyMs) return;
    collected_.steady = std::max(collected_.steady, swr_);
    if (swr_ > 0) collected_.tuned = swr_;
}

// To 1 W below 10 W, else to 5 W
MeterWords power_words(int dots) {
    const float watts = on_scale(ui::meter_marks::kPower, {0, "0"}, dots).value_or(0);
    const long shown = watts < 10 ? std::lround(watts) : 5 * std::lround(watts / 5);
    MeterWords words = {};
    std::snprintf(words.data(), words.size(), "%ld W", shown);
    return words;
}

MeterWords swr_words(int dots) {
    MeterWords words = {};
    if (dots == LastTransmission::kNone) {
        std::snprintf(words.data(), words.size(), "\xE2\x80\x93");  // U+2013
        return words;
    }
    const std::optional<float> swr = on_scale(ui::meter_marks::kSwr, ui::meter_marks::kSwr[0], dots);
    if (!swr) {
        std::snprintf(words.data(), words.size(), ">3");
        return words;
    }
    const long tenths = std::lround(*swr * 10);
    std::snprintf(words.data(), words.size(), "%ld.%ld", tenths / 10, tenths % 10);
    return words;
}

}  // namespace radio
