#include "sound_scale.h"

#include <algorithm>

namespace radio {
namespace {

constexpr int kEndHz = 5000;     // The highest cut of the radio
// Another radio, as the TS-480, answers something else to the questions for the CW pitch and the filter's shift
bool can_be_cw(int hz) { return hz >= 300 && hz <= 1200; }

}  // namespace

SoundScale sound_scale(const FilterView &view) {
    const bool cw = view.kind == FilterKind::Cw;
    if (!view.known() || view.high_hz <= view.low_hz || view.high_hz <= 0 || view.low_hz >= kEndHz) return {};
    if (cw && !(can_be_cw(view.pitch_hz) && can_be_cw((view.low_hz + view.high_hz) / 2))) return {};

    const auto line = [](int hz) { return hz >= 0 && hz <= kEndHz ? hz : -1; };
    return {.low_hz = std::max(0, view.low_hz),
            .high_hz = std::min(kEndHz, view.high_hz),
            .filter_low_hz = line(view.low_hz),
            .filter_high_hz = line(view.high_hz),
            .pitch_hz = cw ? view.pitch_hz : -1};
}

int filter_in_use(const FilterReadings &readings) {
    return readings.cat_mode * 8 + (readings.data ? 4 : 0) + (readings.filter & 3);
}

// Only what was turned: not from all of the voice to a filter that has just become known, nor from one filter to another
FilterLines filter_lines(const SoundScale &shown, const SoundScale &wanted) {
    const bool known = shown.filter_low_hz >= 0 || shown.filter_high_hz >= 0;
    if (!known || shown.filter != wanted.filter) return {};
    const auto line = [&shown](int edge, int was) {
        return edge >= 0 && edge != was && edge >= shown.low_hz && edge <= shown.high_hz ? edge : -1;
    };
    return {.low_hz = line(wanted.filter_low_hz, shown.filter_low_hz),
            .high_hz = line(wanted.filter_high_hz, shown.filter_high_hz)};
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
