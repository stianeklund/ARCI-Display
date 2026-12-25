#include "transverter_offset.h"

namespace radio {
namespace {

constexpr uint64_t kLowestHz = 30'000, kHighestHz = 60'000'000;  // Of the radio

}  // namespace

TransverterOffset transverter_offset(const TransverterReport &report) {
    using Kind = TransverterOffset::Kind;
    const uint64_t hz = report.xo_hz.value_or(0);
    if (report.arci_adds) {
        if (!report.menu_on || (*report.menu_on && !report.xo_hz)) return {.kind = Kind::Unknown};
        if (!*report.menu_on || hz == 0) return {};
        return {.kind = Kind::ByArci, .minus = report.xo_minus, .hz = hz};
    }
    if (!report.display_adds || hz == 0) return {};
    return {.kind = Kind::ByDisplay, .minus = report.xo_minus, .hz = hz};
}

std::optional<uint32_t> number_to_send(uint32_t shown_hz, const TransverterOffset &offset) {
    using Kind = TransverterOffset::Kind;
    if (offset.kind == Kind::Unknown) return {};
    uint64_t radio_hz = shown_hz;
    if (offset.minus) {
        radio_hz += offset.hz;
    } else {
        if (radio_hz < offset.hz) return {};
        radio_hz -= offset.hz;
    }
    if (radio_hz < kLowestHz || radio_hz > kHighestHz) return {};
    return offset.kind == Kind::ByDisplay ? static_cast<uint32_t>(radio_hz) : shown_hz;
}

}  // namespace radio
