// What the sound scope is told. No ESP-IDF headers, so tests on the PC can use it.
#pragma once

#include <cstdint>

namespace sound_scope {

// In pixels of the screen as it is seen. Without a width: not there
struct Area {
    int left = 0, top = 0, width = 0, height = 0;
    bool operator==(const Area &) const = default;
};

struct Place {
    Area area;             // The curve with the waterfall below it
    int curve_height = 0;  // At the top of that area, not more than 88
    bool operator==(const Place &) const = default;
};

enum class Source : uint8_t {
    Radio,  // What is received, and the sidetone
    Sent,   // The microphone as it goes to the radio. Silence while it does not
};

// Of the waterfall. Blue: black, the color, white. Classic: black, dark blue for the noise, blue, yellow, orange-red,
// with the black level lower, so that the noise shows
enum class Colors : uint8_t { Blue, Classic };

// How fast the waterfall runs: 30 rows a second, 15, about 4, which holds over a minute, or 60, which shows a voice
// better. Each row is the peak of its sound, but for Long the mean of its power, which calms the noise. With the finer
// bins Rapid is as Fast
enum class Speed : uint8_t { Fast, Slow, Long, Rapid };

// The settings of the picture. As they stand here it is drawn as it was before there were any
struct Tuning {
    int8_t gain_db = 0;     // Moves the black level: at +6 sound shows that is 6 dB weaker
    uint8_t contrast = 5;   // 0 to 10, see range_db()
    uint8_t averaging = 0;  // Over the lines of a bin. 0 off, 1 to 3: a new line weighs 1/2, 1/4, 1/8
    bool flatten = false;   // Takes the slope of the noise out of the filter's passband, of received sound only
    Speed speed = Speed::Fast;
    Colors colors = Colors::Blue;
    // Darkens the noise of the waterfall, not of the curve: what is alone in its time and frequency fades, and what
    // stays or is strong is as bright as without. 0 off, 1 low, 2 high. Best with flatten. Of received sound only
    uint8_t cleaning = 0;
    bool operator==(const Tuning &) const = default;
};

// From black to white, in dB
constexpr int range_db(int contrast) { return 68 - 4 * contrast; }

struct Look {
    Source source = Source::Radio;
    // While transmitting: the filter's lines are gray, because they do not apply to what is sent. All other colors of the
    // spectrum stay
    bool transmit = false;
    bool wave = false;  // The waveform stands in the place of the curve. It begins empty each time
    // Another scale starts an empty waterfall
    int low_hz = 0, high_hz = 3600;
    // The scale runs from right to left, for the lower sideband. All that is told in Hz goes with it, the waveform does
    // not. It counts as another scale
    bool mirrored = false;
    // The edges of the filter that this scale shows, -1 for none. Flatten works between them
    int passband_low_hz = -1, passband_high_hz = -1;
    // Lines to draw, -1 for none: where the edges go while the filter is changed and the scale is still the old one
    int line_low_hz = -1, line_high_hz = -1;
    int pitch_hz = -1;                            // A line in the curve, -1 for none
    // What the listening filter lets the speaker have of the received sound, -1 without one: then all of it is heard.
    // Only the curve shows it, gray beside these edges, and not with the sent sound
    int heard_low_hz = -1, heard_high_hz = -1;
    int covered_rows = 0;  // At the bottom, in pixels: something of LVGL lies over them
    Tuning tuning{};
    int af_gain = -1;  // Of the radio, -1 while not known. After a change the noise is followed fast for a moment
    bool operator==(const Look &) const = default;
};

}  // namespace sound_scope
