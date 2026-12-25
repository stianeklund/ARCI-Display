// The value that is being turned on the console, as the top panel shows it.
#pragma once

#include <array>
#include <cstdint>

namespace ui {

struct TurnedValue {
    enum class Track : uint8_t { None, Level, Offset };  // None: a place in the filter, or only a word
    enum class Judge : uint8_t { Swr, Alc, Compression };
    struct Tick {
        const char *text = nullptr;  // Until the first one without text
        float at = 0;                // 0 to 1 of its range
    };
    static constexpr int kMaxTicks = 5;

    const char *label = "";
    const char *short_label = "";  // Used when the label and the value do not fit beside each other
    const char *text = "";
    Track track = Track::Level;
    float fraction = 0;        // 0 to 1 of its range
    Judge judge = Judge::Swr;  // The meter that tells on transmit whether the value is right
    std::array<Tick, kMaxTicks> ticks = {};
};

}  // namespace ui
