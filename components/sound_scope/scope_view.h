// All the drawing into memory, and which parts of it make up the pictures on the screen. No ESP-IDF headers, so tests
// on the PC can use it. The pictures lie in PSRAM, where one large write disturbs the audio: so a tick writes at most
// kWriteBytesPerTick, what takes more is spread over ticks, and what was never written is never shown.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "sound_scope_types.h"
#include "spectrum.h"

namespace sound_scope {

// The nearest colour the screen can show, as screen_color() of the theme takes it: else the panel behind the wave would
// be another grey than the panel around it
constexpr uint16_t rgb565(uint32_t rgb) {
    const uint32_t r = ((rgb >> 16 & 255) * 31 + 127) / 255;
    const uint32_t g = ((rgb >> 8 & 255) * 63 + 127) / 255;
    const uint32_t b = ((rgb & 255) * 31 + 127) / 255;
    return static_cast<uint16_t>(r << 11 | g << 5 | b);
}
constexpr uint16_t kBlack = 0;
constexpr uint16_t kFillColor = rgb565(0x0c325c);
constexpr uint16_t kCurveColor = rgb565(0xa0d0ff);
constexpr uint16_t kRuleColor = rgb565(0x2e333a);  // The baseline of the curve
constexpr uint16_t kFilterColor = rgb565(0xd46ad0);
constexpr uint16_t kPitchColor = rgb565(0xf2a93b);
// While transmitting
constexpr uint16_t kTransmitFillColor = rgb565(0x5c1812);
constexpr uint16_t kTransmitCurveColor = rgb565(0xffb0a0);
constexpr uint16_t kTransmitFilterColor = rgb565(0x6a6d73);
constexpr uint16_t kWaveColor = rgb565(0xff4232);
constexpr uint16_t kPanelColor = rgb565(0x111317);  // Behind the wave

// A part of one of the pictures, to be copied to the screen
struct Blit {
    const uint16_t *picture;
    int stride, rows;  // Of the picture
    int x, y, width, height;
    int to_x, to_y;  // On the screen
};

class View {
public:
    static constexpr int kMinWidth = 16;
    static constexpr int kMaxWidth = 1232;
    static constexpr int kMaxHeight = 196;
    static constexpr size_t kBackgroundPixels = size_t{kMaxWidth} * kMaxHeight;
    static constexpr size_t kCurvePixels = size_t{kMaxWidth} * kMaxHeight;
    static constexpr size_t kRingPixels = 2 * size_t{kMaxWidth} * kMaxHeight;
    static constexpr int kMaxWaveWidth = 320;
    static constexpr int kMaxWaveHeight = 140;
    static constexpr int kWaveColumnWidth = 3;  // 2 pixels of bar and a gap
    // Of the wave's ring: its width in whole columns, and each column twice
    static constexpr int kMaxWaveRing = (kMaxWaveWidth + kWaveColumnWidth - 1) / kWaveColumnWidth * kWaveColumnWidth;
    static constexpr size_t kWaveRingPixels = 2 * size_t{kMaxWaveRing} * kMaxWaveHeight;
    static constexpr size_t kWavePixels = kWaveRingPixels + size_t{kMaxWaveWidth} * kMaxWaveHeight;  // And an empty one
    static constexpr size_t kWriteBytesPerTick = 32 * 1024;
    static constexpr size_t kMaxSamplesPerTick = 3072;  // More would be more lines than a tick may write
    static constexpr size_t kMaxBlits = 5;              // 3 of the spectrum, 2 of the wave

    // Kept by the caller, of the sizes above. They may hold anything
    struct Memory {
        uint16_t *background;  // Black and the lines: what shows where there is no sound yet
        uint16_t *curve;
        uint16_t *ring;  // Of the waterfall, with each line twice
        uint16_t *wave;  // kWavePixels
        int16_t *fft;    // kFftPoints, 16-byte aligned
    };

    void init(const Memory &memory, Transform transform, void *context);
    // The pictures begin empty. False for a place that does not fit
    bool open(const Places &places);

    // The next look that asks for the wave finds it empty: for one that was out of sight with no look to say so
    void forget_wave() { look_.wave = false; }

    // A tick: begin(), feed() for the new sound, finish(). After that blits() is what there is to show
    void begin(const Look &look);
    void feed(std::span<const int16_t> sound);
    void finish();
    // Returns how many of them make up the pictures in sight, 0 while there is nothing to show yet
    size_t blits(std::array<Blit, kMaxBlits> &out) const;

    // Bytes written into the pictures since begin()
    size_t written() const { return written_; }

private:
    static constexpr size_t kHistory = 6;  // Lines, whose peak the curve shows
    static constexpr uint32_t kWaveColumnSamples = kInputHz / 30;

    // One column of the curve: black above top, the line down to bottom, the fill below. A mark covers all of it
    struct Column {
        uint8_t top, bottom;
        uint16_t mark;  // Its colour, 0 for none
        bool transmit;  // The colours of line and fill
        bool operator==(const Column &) const = default;
    };
    // First of the two columns of each line, -1 for none
    struct Marks {
        int filter_low = -1, filter_high = -1, pitch = -1;
        bool operator==(const Marks &) const = default;
    };
    // The lines in the background
    struct Overlay {
        int height = 0, curve_height = 0, width = 0;
        Marks marks;
        uint16_t filter_color = kFilterColor;
        bool operator==(const Overlay &) const = default;
    };

    bool has_spectrum() const { return places_.spectrum.width != 0; }
    bool wave_shown() const { return look_.wave && places_.wave.width != 0; }
    int waterfall_height() const { return places_.spectrum.height - places_.curve_height; }
    void apply(const Look &look);
    Marks marks_of(const Look &look) const;
    void reset_spectrum(const Look &look);
    void restart_sound(Source source);
    void reset_wave();
    void set_filter_columns(const Marks &marks, uint16_t color);
    void mark_line(size_t row, uint16_t *pixels);
    void add_line(const Spectrum::Line &line);
    void add_column(uint32_t peak);
    void paint(uint16_t *picture, size_t pixels, size_t &painted, uint16_t color);
    void draw_overlay(const Overlay &overlay, bool erase);
    void fill(int left, int top, int width, int height, uint16_t color);
    void update_heights();
    uint16_t mark_at(int x) const;
    Column target(int x) const;
    void draw_column(int x, const Column &next, bool all);
    void draw_curve();
    size_t spectrum_blits(std::span<Blit> out) const;
    size_t wave_blits(std::span<Blit> out) const;

    Memory memory_{};
    Spectrum spectrum_;
    Places places_{};
    Look look_{};
    bool fresh_ = true;  // Nothing of look_ is applied
    Marks marks_{};
    size_t written_ = 0;
    size_t background_painted_ = 0;  // Pixels of the background that have been painted black once
    size_t empty_wave_painted_ = 0;  // The same of the empty wave, in the panel's colour
    Overlay overlay_{};              // As drawn
    std::array<std::array<uint16_t, 256>, 2> palettes_{};  // Receiving and transmitting

    // The waterfall
    size_t newest_ = 0;  // Row of the ring
    size_t lines_ = 0;   // Valid ones, from the newest
    std::array<uint16_t, 4> filter_columns_{};
    size_t filter_count_ = 0;
    uint16_t filter_color_ = kFilterColor;
    std::array<std::array<uint16_t, 4>, kMaxHeight> under_filter_{};  // What the filter lines cover, for each row
    std::array<uint16_t, kMaxWidth> bin_{};  // Each pixel's place between the bins
    std::array<uint8_t, kMaxWidth> part_{};

    // The curve
    std::array<Spectrum::Line, kHistory> history_{};
    size_t history_next_ = 0;
    bool heard_ = false;  // A line since the reset
    bool heights_old_ = false;
    std::array<uint8_t, kMaxWidth> height_{};
    std::array<uint8_t, kMaxWidth> peak_{};  // Scratch of update_heights()
    std::array<Column, kMaxWidth> drawn_{};
    int known_ = 0;  // Columns from the left whose picture is drawn_
    int cursor_ = 0;

    // The wave
    size_t column_next_ = 0;
    size_t columns_ = 0;  // Valid ones, to the newest
    uint32_t column_peak_ = 0;
    uint32_t column_samples_ = 0;
};

}  // namespace sound_scope
