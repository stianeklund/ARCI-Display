#include "frequency_entry.h"

namespace radio {
namespace {

constexpr size_t kMostDigits = 9, kMostPoints = 2;
constexpr uint32_t kHighestShownHz = 999'999'999;

std::optional<uint32_t> reachable(uint64_t hz, const TransverterOffset &offset) {
    if (hz > kHighestShownHz || !number_to_send(static_cast<uint32_t>(hz), offset)) return {};
    return static_cast<uint32_t>(hz);
}

}  // namespace

void FrequencyEntry::type(char character) {
    const bool point = character == '.';
    if (point ? points_ == kMostPoints : (character < '0' || character > '9' || digits() == kMostDigits)) return;
    text_[length_++] = character;
    points_ += point;
}

void FrequencyEntry::erase() {
    if (empty()) return;
    points_ -= text_[--length_] == '.';
    text_[length_] = '\0';
}

std::optional<uint32_t> FrequencyEntry::hz(const TransverterOffset &offset) const {
    if (digits() == 0) return {};
    uint64_t number = 0;
    uint64_t one = 1;  // number / one is what was typed
    int decimals = 0;
    bool after_point = false;
    for (size_t i = 0; i < length_; i++) {
        if (text_[i] == '.') {
            after_point = true;
            continue;
        }
        number = number * 10 + static_cast<uint64_t>(text_[i] - '0');
        if (after_point) {
            one *= 10;
            decimals++;
        }
    }

    if (points_ == 2) {  // 14.195.5 is 14.195.500
        for (; decimals < 6; decimals++) number *= 10;
        return reachable(number, offset);
    }
    const auto in_units_of = [&](uint64_t unit_hz) { return (number * unit_hz + one / 2) / one; };
    const uint64_t unit_hz = number > 60'000 * one ? 1 : number < 100 * one ? 1'000'000 : 1'000;
    std::optional<uint32_t> result = reachable(in_units_of(unit_hz), offset);
    if (offset.active()) {
        if (!result) result = reachable(in_units_of(1'000'000), offset);
        if (!result) result = reachable(in_units_of(1'000), offset);
    }
    return result;
}

}  // namespace radio
