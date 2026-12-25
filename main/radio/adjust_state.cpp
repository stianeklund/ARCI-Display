#include "adjust_state.h"

#include <array>

namespace radio {
namespace {

constexpr uint32_t kGainShownMs = 2000;
// ARCI closes 5 s after the last step. Its UIMN0; can still be damaged on the line, or held back
// because the display switched the updates off (UIDE0)
constexpr uint32_t kConsoleShownMs = 6000;
constexpr uint32_t kCloseAnswerMs = 1000;

struct Range {
    Control control;
    std::string_view code;  // After "UI"
    size_t digits;
    int min, max;  // As ARCI turns them. With min below 0 there is a sign before the digits
};

constexpr std::array<Range, 15> kRanges = {{
    {Control::Power, "PC", 3, 5, 100},
    {Control::TxMonitor, "ML", 3, 0, 20},
    {Control::CwCarrier, "CG", 3, 0, 100},
    {Control::KeyingSpeed, "KS", 3, 4, 60},
    {Control::Nr1Level, "RL", 3, 1, 10},
    {Control::Nr2Speed, "RS", 3, 0, 9},
    {Control::NbLevel, "NL", 3, 1, 10},
    {Control::ProcInput, "PI", 3, 0, 100},
    {Control::ProcOutput, "PO", 3, 0, 100},
    {Control::Notch, "NF", 3, 0, 127},
    {Control::IfShift, "IS", 4, 300, 1000},
    {Control::RitXitOffset, "RI", 4, -9999, 9999},
    {Control::DataMode, "DA", 1, 0, 1},
    {Control::AfGain, "", 0, 0, 255},
    {Control::RfGain, "", 0, 0, 255},
}};

constexpr const Range &range_of(Control control) { return kRanges[static_cast<size_t>(control)]; }

constexpr bool in_order() {
    for (size_t i = 0; i < kRanges.size(); ++i) {
        if (static_cast<size_t>(kRanges[i].control) != i) return false;
    }
    return true;
}
static_assert(in_order(), "range_of() uses the control as the index");

bool in_range(const Range &range, int value) { return value >= range.min && value <= range.max; }

std::optional<int> read_value(const Range &range, std::string_view text) {
    bool negative = false;
    if (range.min < 0) {
        if (text.empty() || (text[0] != '+' && text[0] != '-')) return std::nullopt;
        negative = text[0] == '-';
        text.remove_prefix(1);
    }
    if (text.size() != range.digits) return std::nullopt;
    int value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return std::nullopt;
        value = value * 10 + (c - '0');
    }
    if (negative) value = -value;
    return in_range(range, value) ? std::optional(value) : std::nullopt;
}

}  // namespace

ConsoleMessage parse_console_message(std::string_view text) {
    if (text.ends_with(';')) text.remove_suffix(1);
    if (!text.starts_with("UI") || text.size() < 5) return {};
    const std::string_view code = text.substr(2, 2);
    const std::string_view value_text = text.substr(4);

    // UIMN1 says that something is open, but not what
    if (code == "MN") return {.kind = value_text == "0" ? ConsoleMessage::Kind::Close : ConsoleMessage::Kind::None};
    for (const Range &range : kRanges) {
        if (range.code != code) continue;
        const std::optional<int> value = read_value(range, value_text);
        if (!value) return {};
        return {ConsoleMessage::Kind::Value, range.control, static_cast<int16_t>(*value)};
    }
    return {};
}

void AdjustState::console(const ConsoleMessage &message, uint32_t now_ms) {
    tick(now_ms);
    switch (message.kind) {
        case ConsoleMessage::Kind::None:
            break;
        case ConsoleMessage::Kind::Value:
            // Probably sent before ARCI knew of the close
            if (closing_ && closing_->control == message.control) {
                late_ = Entry{message.control, message.value, now_ms};
                break;
            }
            console_ = Entry{message.control, message.value, now_ms};
            gain_.reset();
            break;
        case ConsoleMessage::Kind::Close:
            console_.reset();
            closing_.reset();
            late_.reset();
            break;
    }
}

void AdjustState::gain(Control control, std::optional<int> &known, int value, uint32_t now_ms) {
    if (!in_range(range_of(control), value)) return;
    const bool changed = known && *known != value;
    known = value;
    if (changed) gain_ = Entry{control, value, now_ms};
}

bool AdjustState::close(uint32_t now_ms) {
    if (!console_) return false;
    closing_ = Entry{console_->control, console_->value, now_ms};
    late_.reset();
    console_.reset();
    return true;
}

void AdjustState::tick(uint32_t now_ms) {
    if (gain_ && now_ms - gain_->since_ms > kGainShownMs) gain_.reset();
    if (console_ && now_ms - console_->since_ms > kConsoleShownMs) console_.reset();
    if (closing_ && now_ms - closing_->since_ms > kCloseAnswerMs) {
        closing_.reset();
        if (late_ && !console_) console_ = late_;  // ARCI did not close it, or opened it again
        late_.reset();
    }
}

std::optional<Adjustment> AdjustState::shown() const {
    const std::optional<Entry> &entry = gain_ ? gain_ : console_;
    if (!entry) return std::nullopt;
    const Range &range = range_of(entry->control);
    return Adjustment{entry->control, entry->value, range.min, range.max, !gain_};
}

}  // namespace radio
