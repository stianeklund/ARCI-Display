// The S meter over the last minute of receiving: one column for each second, with the highest sample in it.
#pragma once

#include <array>
#include <cstdint>

namespace radio {

class SignalHistory {
public:
    static constexpr int kColumns = 60;
    static constexpr uint32_t kColumnMs = 1000;
    static constexpr int8_t kEmpty = -1;  // Before the first sample, and between before and after a transmission
    using Columns = std::array<int8_t, kColumns>;  // Dots, the oldest first

    SignalHistory() { clear(); }

    // ARCI sends a meter only when it changes: the value stays until the next one. Samples on transmit are ignored
    // Each of these three returns true when the columns changed
    bool sample(int dots, uint32_t now_ms);
    bool set_transmit(bool transmit, uint32_t now_ms);  // No time goes by on transmit
    bool tick(uint32_t now_ms);
    void clear();

    const Columns &columns() const { return columns_; }

private:
    bool push(int8_t column);

    Columns columns_;
    int8_t value_ = kEmpty, highest_ = kEmpty;  // Of the meter now, and in the running second
    uint32_t since_ = 0;                        // The start of the running second. On transmit: how far it had come
    bool transmit_ = false;
};

}  // namespace radio
