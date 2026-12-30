#include "sound_scale.h"

#include <algorithm>

namespace radio {
namespace {

constexpr int kRoomPercent = 4;  // Of the width of the filter, on each side
constexpr int kEndHz = 5000;     // The highest cut of the radio
// Another radio, as the TS-480, answers something else to the questions for the CW pitch and the filter's shift
bool can_be_cw(int hz) { return hz >= 300 && hz <= 1200; }

}  // namespace

SoundScale sound_scale(const FilterView &view) {
    const bool cw = view.kind == FilterKind::Cw;
    if (!view.known() || view.high_hz <= view.low_hz || view.high_hz <= 0 || view.low_hz >= kEndHz) return {};
    if (cw && !(can_be_cw(view.pitch_hz) && can_be_cw((view.low_hz + view.high_hz) / 2))) return {};

    const int room = (view.high_hz - view.low_hz) * kRoomPercent / 100;
    const auto line = [](int hz) { return hz >= 0 && hz <= kEndHz ? hz : -1; };
    return {.low_hz = std::max(0, view.low_hz - room),
            .high_hz = std::min(kEndHz, view.high_hz + room),
            .filter_low_hz = line(view.low_hz),
            .filter_high_hz = line(view.high_hz),
            .pitch_hz = cw ? view.pitch_hz : -1};
}

const SoundScale &RestedScale::at(const SoundScale &wanted, uint32_t now_ms) {
    if (!started_ || wanted != wanted_) {
        wanted_ = wanted;
        wanted_since_ = now_ms;
    }
    if (!started_ || now_ms - wanted_since_ >= kRestMs) shown_ = wanted_;
    started_ = true;
    return shown_;
}

}  // namespace radio
