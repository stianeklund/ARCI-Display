#include "delay_meter.h"

#include <algorithm>
#include <cstdlib>

namespace rrc {
namespace {

int32_t since(uint32_t now_us, uint32_t then_us) {
    return static_cast<int32_t>(now_us - then_us);
}

int32_t peak_of(const board_audio::Block &block) {
    int32_t peak = 0;
    for (const int16_t sample : block) {
        peak = std::max<int32_t>(peak, std::abs(sample));
    }
    return peak;
}

}  // namespace

int32_t DelayMeter::threshold() const {
    return std::max(floor_ * kThresholdOverFloor, kMinThreshold);
}

void DelayMeter::edge(uint32_t edge_us) {
    state_ = State::kWaitingForTone;
    edge_us_ = edge_us;
}

std::optional<uint32_t> DelayMeter::speaker(uint32_t now_us, bool silent) {
    silent_blocks_ = silent ? std::min(silent_blocks_ + 1, kQuietBlocks) : 0;
    sounding_ = !silent;
    if (state_ != State::kWaitingForTone) {
        return std::nullopt;
    }
    if (since(now_us, edge_us_) > kToneStartLimitUs) {
        state_ = State::kIdle;  // Nothing to measure: the contact started no tone
        return std::nullopt;
    }
    if (silent) {
        return std::nullopt;
    }
    state_ = State::kWaitingForSound;
    handover_us_ = now_us;
    return now_us - edge_us_;
}

std::optional<uint32_t> DelayMeter::microphone(uint32_t end_us, const board_audio::Block &block) {
    if (sounding_) {
        tone_peak_ = std::max(tone_peak_, peak_of(block));
    }
    if (quiet()) {
        floor_ += (peak_of(block) - floor_) / 16;
        return std::nullopt;
    }
    if (state_ != State::kWaitingForSound) {
        return std::nullopt;
    }
    for (size_t i = 0; i < block.size(); ++i) {
        const uint32_t sample_us = end_us - static_cast<uint32_t>(block.size() - 1 - i) * board_audio::kSampleUs;
        if (since(sample_us, handover_us_) < 0 || std::abs(block[i]) <= threshold()) {
            continue;  // Captured before the tone was handed over, or no clear sound
        }
        state_ = State::kIdle;
        if (since(sample_us, handover_us_) < kEarliestSoundUs) {
            ++rejected_.too_early;
            return std::nullopt;
        }
        if (since(sample_us, edge_us_) > kMaxDelayUs) {
            ++rejected_.too_late;
            return std::nullopt;
        }
        return sample_us - edge_us_;
    }
    if (since(end_us, edge_us_) > kGiveUpUs) {
        state_ = State::kIdle;
        ++rejected_.not_heard;
    }
    return std::nullopt;
}

}  // namespace rrc
