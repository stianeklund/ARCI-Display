// The SHIFT/WIDTH knob of ARCI in the settings and in the strips.
//
// While the settings are open the display says so with UISN1;, again and again, and with UISN0; when they close. A strip
// does the same with UISN2;, and UISN3; says that the knob is for the listening filter. ARCI then sends the knob here:
// UIKNW+1; (the outer shaft, WIDTH), UIKNS-1; (the inner one, SHIFT), UIKNP; (a push) and UIKNH; (held). In a strip ARCI
// keeps SHIFT while it has a level open; for the listening filter it sends no push. When ARCI hears none of them for
// 5 s, the knob is the filter of the radio again.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string_view>

namespace radio {

inline constexpr char kSettingsOpen[] = "UISN1;", kSettingsClosed[] = "UISN0;";
inline constexpr char kStripOpen[] = "UISN2;", kStripClosed[] = "UISN0;";
inline constexpr char kListening[] = "UISN3;";
inline constexpr uint32_t kTellOpenMs = 2000;

struct KnobEvent {
    enum class Kind : uint8_t { None, Width, Shift, Push, Hold };
    Kind kind = Kind::None;
    int8_t clicks = 0;   // Of Width and Shift: 1 to 9, or negative to the left
    uint32_t at_ms = 0;  // When it arrived
};

// Reads a UIKN..; message, with or without the ';'. Kind::None for every other, damaged or cut text
KnobEvent parse_knob_event(std::string_view text, uint32_t now_ms);

// From the parser task to the LVGL task, in order. One task may call push(), and one take()
class KnobQueue {
public:
    static constexpr uint32_t kSize = 32;

    bool push(const KnobEvent &event);  // False when it is full: the event is lost
    KnobEvent take();                   // Kind::None when there is nothing

private:
    std::array<KnobEvent, kSize> events_ = {};
    std::atomic<uint32_t> pushed_{0}, taken_{0};
};

// How many steps a click of a long range counts for: more when the knob is turned fast
class KnobSpeed {
public:
    int steps(const KnobEvent &event);

private:
    KnobEvent last_;
};

}  // namespace radio
