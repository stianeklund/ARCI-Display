// Where everything of the large filter stands: its figures, lines and touch areas. It only calculates.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "main_screen/layout.h"
#include "theme/painter.h"

namespace ui {

enum class FilterHandle : uint8_t { None, LowCut, HighCut, Width, Shift, Notch };

struct LargeFilterData {
    enum class Form : uint8_t {
        Closed,
        Filter,  // Opened by touch, with the keys A and B. The strip gives the frame with the name and CLOSE
        Notch,   // The same for the notch, with its keys
        Knob,    // Shown while a knob of ARCI turns a value: no keys, over the full width
    };
    enum class Handles : uint8_t { Cuts, WidthAndShift, Width };

    struct Ruler {
        int from_hz = 0, to_hz = 3600;
        int minor_hz = 100, major_hz = 500;
        bool operator==(const Ruler &) const = default;
    };

    Form form = Form::Closed;
    Handles handles = Handles::Cuts;
    Ruler ruler = {};
    int low_hz = 0, high_hz = -1;  // High below low: not known. The low edge may be below 0
    int width_hz = 0, center_hz = 0;
    int pitch_hz = 0;              // A mark on the filter in CW, 0: none
    int notch_hz = 0;              // 0: no line for it
    bool notch_wide = false;
    FilterHandle active = FilterHandle::None;  // Amber: what is being changed
    int filter = -1;                           // The chosen key: 0 is A, 1 is B
    int notch = -1;                            // The same: OFF AUTO MAN WIDE
    int marked = -1;                           // The key of the notch where the SHIFT/WIDTH knob of ARCI is
    bool auto_notch = true;                    // AUTO can be chosen
    bool solid = true;                         // Filled, or only the outline
    std::optional<bool> listen = {};           // The key LISTEN beside A and B, and whether it is on. Empty: no key
    bool listening = false;                    // The picture is of the listening filter of the display
    int radio_low_hz = 0, radio_high_hz = -1;  // Then the filter of the radio, an outline behind it
    bool mirrored = false;                     // The ruler runs from right to left, as the waterfall does then

    bool known() const { return high_hz >= low_hz; }
    bool operator==(const LargeFilterData &) const = default;
};

struct LargeFilterLayout {
    enum class Ink : uint8_t { Value, Idle, On };
    struct Label {
        std::array<char, 16> text = {};
        float x = 0, y = 0;
        TextSize size = TextSize::k20;
        Ink ink = Ink::Value;
        Align align = Align::Left;
        Weight weight = Weight::Bold;

        Rect area() const;
        bool operator==(const Label &) const = default;
    };
    enum : size_t { kName, kValue, kLowFigure, kLowWord, kHighFigure, kHighWord, kNotchWord, kListen, kLabels };

    struct Line {  // From an edge or the notch down to its grip
        float x = 0, top = 0;
        bool shown = false, active = false;
        bool operator==(const Line &) const = default;
    };
    enum : size_t { kLow, kHigh, kNotch, kLines };

    struct Zone {  // Where a finger takes a handle
        FilterHandle handle = FilterHandle::None;
        float left = 0, right = 0;
        float factor = 1;  // Hz of the value for each Hz of the finger
        float anchor = 0;  // Where the handle is seen. The zones never have the line of another one in them
    };
    static constexpr int kMaxZones = 4;
    static constexpr float kLeastZone = 56;  // Less only when there is no room between the lines

    static constexpr float kTop = main_layout::kBottomRowY + 49, kBaseY = kTop + 18;  // Of the body
    static constexpr float kFigureY = main_layout::kBottomRowY + 27;
    static constexpr float kKeysWidth = 142, kSignWidth = 56;                         // The keys of the notch, − and +
    static constexpr float kListenX = main_layout::kMargin + 138, kListenWidth = 92;  // The key LISTEN, apart from A and B

    static LargeFilterLayout of(const LargeFilterData &data);

    float place(float hz) const;  // Within the ruler
    std::span<const Zone> touch() const { return {zones.data(), static_cast<size_t>(zone_count)}; }

    LargeFilterData::Ruler ruler;
    float left = 0, right = 0;  // The ends of the ruler
    bool mirrored = false;      // Higher is to the left
    float low = 0, high = 0, slope = 0;  // The left and right end of the body
    float gap_from = 0, gap_to = 0;  // What the notch takes away
    float mark = 0;                  // The pitch. 0: none
    float radio_from = 0, radio_to = 0;  // The outline of the radio's filter. None when they are equal
    std::array<Label, kLabels> labels;
    std::array<Line, kLines> lines;
    std::array<Zone, kMaxZones> zones;
    int zone_count = 0;

private:
    void place_figures(const LargeFilterData &data);
    void place_notch_figures(const LargeFilterData &data);
    void place_name(const LargeFilterData &data);
    void place_zones(const LargeFilterData &data);
    float flipped(float x) const { return left + right - x; }
    void mirror(const LargeFilterData &data);
};

}  // namespace ui
