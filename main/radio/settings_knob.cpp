#include "settings_knob.h"

namespace radio {
namespace {

// Clicks closer together than this. The same as for the values in the MULTI menu of ARCI
constexpr uint32_t kFastMs = 125, kVeryFastMs = 65;

}  // namespace

KnobEvent parse_knob_event(std::string_view text, uint32_t now_ms) {
    using Kind = KnobEvent::Kind;
    constexpr std::string_view kPrefix = "UIKN";
    if (!text.starts_with(kPrefix)) return {};
    text.remove_prefix(kPrefix.size());
    if (text.ends_with(';')) text.remove_suffix(1);
    if (text == "P") return {Kind::Push, 0, now_ms};
    if (text == "H") return {Kind::Hold, 0, now_ms};
    if (text.size() != 3 || (text[0] != 'W' && text[0] != 'S') || (text[1] != '+' && text[1] != '-') ||
        text[2] < '1' || text[2] > '9') {
        return {};
    }
    const int clicks = text[2] - '0';
    return {text[0] == 'W' ? Kind::Width : Kind::Shift, static_cast<int8_t>(text[1] == '+' ? clicks : -clicks), now_ms};
}

bool KnobQueue::push(const KnobEvent &event) {
    const uint32_t at = pushed_.load(std::memory_order_relaxed);
    if (at - taken_.load(std::memory_order_acquire) == kSize) return false;
    events_[at % kSize] = event;
    pushed_.store(at + 1, std::memory_order_release);
    return true;
}

KnobEvent KnobQueue::take() {
    const uint32_t at = taken_.load(std::memory_order_relaxed);
    if (at == pushed_.load(std::memory_order_acquire)) return {};
    const KnobEvent event = events_[at % kSize];
    taken_.store(at + 1, std::memory_order_release);
    return event;
}

int KnobSpeed::steps(const KnobEvent &event) {
    const bool goes_on = event.kind == last_.kind && (event.clicks > 0) == (last_.clicks > 0);
    const uint32_t since = event.at_ms - last_.at_ms;
    last_ = event;
    if (!goes_on) return 1;
    return since < kVeryFastMs ? 5 : since < kFastMs ? 2 : 1;
}

}  // namespace radio
