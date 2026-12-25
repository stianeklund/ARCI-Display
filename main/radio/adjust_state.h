// The value the operator is turning, for the one place on the screen that shows it.
//
// ARCI opens a value by sending it (UIPC050;), repeats that message on every step, and closes it with
// UIMN0;. It changes to another control without closing the first. The last message is therefore the
// whole truth: the parser task may overwrite a message that was not read yet, but must never drop the
// last one. AF and RF gain have no such messages, they show when the gain changes.
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace radio {

enum class Control : uint8_t {
    Power,         // W
    TxMonitor,
    CwCarrier,     // %
    KeyingSpeed,   // WPM
    Nr1Level,
    Nr2Speed,      // 0-9 is 2-20 ms
    NbLevel,
    ProcInput,
    ProcOutput,
    Notch,         // Position, not Hz
    IfShift,       // Hz
    RitXitOffset,  // Hz
    DataMode,      // 0 or 1
    AfGain,
    RfGain,
};

struct ConsoleMessage {
    enum class Kind : uint8_t { None, Value, Close };
    Kind kind = Kind::None;
    Control control = Control::Power;  // Only with Kind::Value, as is value
    int16_t value = 0;
};
static_assert(sizeof(ConsoleMessage) == 4, "std::atomic<ConsoleMessage> must need no lock");

// Reads a UI..; message, with or without the ';'. Kind::None for every other, damaged or cut text
ConsoleMessage parse_console_message(std::string_view text);

struct Adjustment {
    Control control = Control::Power;
    int value = 0;
    int min = 0, max = 0;
    bool by_console = false;  // Opened by ARCI, which also closes it. Otherwise it closes by itself

    float fraction() const { return fraction_of(value); }
    float fraction_of(int any_value) const { return static_cast<float>(any_value - min) / static_cast<float>(max - min); }
    bool operator==(const Adjustment &) const = default;
};

class AdjustState {
public:
    void console(const ConsoleMessage &message, uint32_t now_ms);
    // Every value read from the radio. The first one is not a change and shows nothing
    void af_gain(int value, uint32_t now_ms) { gain(Control::AfGain, af_, value, now_ms); }
    void rf_gain(int value, uint32_t now_ms) { gain(Control::RfGain, rf_, value, now_ms); }
    // The operator closes ARCI's value on the display. True when UIMN0; must be sent
    bool close(uint32_t now_ms);
    void tick(uint32_t now_ms);

    std::optional<Adjustment> shown() const;
    // Also while a gain is shown on top of it
    std::optional<Control> open_in_arci() const { return console_ ? std::optional(console_->control) : std::nullopt; }

private:
    struct Entry {
        Control control;
        int value;
        uint32_t since_ms;
    };
    void gain(Control control, std::optional<int> &known, int value, uint32_t now_ms);

    std::optional<Entry> console_;
    std::optional<Entry> gain_;     // On top of console_
    std::optional<Entry> closing_;  // Closed on the display, ARCI has not answered yet
    std::optional<Entry> late_;     // The last value of that control since. Shown if no answer comes
    std::optional<int> af_, rf_;
};

}  // namespace radio
