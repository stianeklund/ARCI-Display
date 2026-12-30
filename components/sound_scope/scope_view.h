// All the drawing into memory, and which parts of it make up the picture on the screen. No ESP-IDF headers, so tests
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

constexpr uint16_t rgb565(uint32_t rgb) {
    return static_cast<uint16_t>(((rgb >> 8) & 0xf800) | ((rgb >> 5) & 0x07e0) | ((rgb >> 3) & 0x001f));
}
constexpr uint16_t kBlack = 0;
constexpr uint16_t kFillColor = rgb565(0x0c325c);
constexpr uint16_t kCurveColor = rgb565(0xa0d0ff);
constexpr uint16_t kRuleColor = rgb565(0x2e333a);  // The baseline of the curve, and the edges of a wave
constexpr uint16_t kFilterColor = rgb565(0xd46ad0);
constexpr uint16_t kPitchColor = rgb565(0xf2a93b);
constexpr uint16_t kWaveColor = rgb565(0xff4232);

// A part of one of the pictures, to be copied into the area
struct Blit {
    const uint16_t *picture;
    int stride, rows;  // Of the picture
    int x, y, width, height;
    int to_x, to_y;  // In the area
};

class View {
public:
    static constexpr int kMinWidth = 16;
    static constexpr int kMaxWidth = 1232;
    static constexpr int kMaxHeight = 196;
    static constexpr size_t kBackgroundPixels = size_t{kMaxWidth} * kMaxHeight;
    static constexpr size_t kCurvePixels = size_t{kMaxWidth} * kMaxHeight;
    static constexpr size_t kRingPixels = 2 * size_t{kMaxWidth} * kMaxHeight;
    static constexpr size_t kWriteBytesPerTick = 32 * 1024;
    static constexpr size_t kMaxSamplesPerTick = 4096;  // More would be more lines than a tick may write
    static constexpr size_t kMaxBlits = 3;

    // Kept by the caller, of the sizes above. They may hold anything
    struct Memory {
        uint16_t *background;  // Black and the lines: what shows where there is no sound yet
        uint16_t *curve;
        uint16_t *ring;  // Of the waterfall or of the wave, with each line or column twice
        int16_t *fft;    // kFftPoints, 16-byte aligned
    };

    void init(const Memory &memory, Transform transform, void *context);
    // The picture begins empty. False for an area that does not fit
    bool open(const Area &area);

    // A tick: begin(), feed() for the new sound, finish(). After that blits() is the whole picture
    void begin(const Look &look);
    void feed(std::span<const int16_t> sound);
    void finish();
    // Returns how many of them make up the picture, 0 while there is nothing to show yet
    size_t blits(std::array<Blit, kMaxBlits> &out) const;

    // Bytes written into the pictures since begin()
    size_t written() const { return written_; }

private:
    static constexpr size_t kHistory = 6;  // Lines, whose peak the curve shows
    static constexpr int kColumnWidth = 4;  // Of a wave: 3 pixels of bar and a gap
    static constexpr uint32_t kColumnSamples = kInputHz / 60;

    // One column of the curve: black above top, the line down to bottom, the fill below. A mark covers all of it
    struct Column {
        uint8_t top, bottom;
        uint16_t mark;  // Its colour, 0 for none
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
        bool wave = false;
        Marks marks;
        bool operator==(const Overlay &) const = default;
    };

    int waterfall_height() const { return area_.height - area_.curve_height; }
    bool spectrum_shown() const { return look_.show == Show::Spectrum; }
    void apply(const Look &look);
    Marks marks_of(const Look &look) const;
    void reset_spectrum(const Look &look);
    void reset_wave();
    void set_filter_columns(const Marks &marks);
    void mark_line(size_t row, uint16_t *pixels);
    void add_line(const Spectrum::Line &line);
    void add_column(uint32_t peak);
    void draw_overlay(const Overlay &overlay, bool erase);
    void fill(int left, int top, int width, int height, uint16_t color);
    void update_heights();
    uint16_t mark_at(int x) const;
    Column target(int x) const;
    void draw_column(int x, const Column &next, bool all);
    void draw_curve();

    Memory memory_{};
    Spectrum spectrum_;
    Area area_{};
    Look look_{};
    bool fresh_ = true;  // Nothing of look_ is applied
    Marks marks_{};
    size_t written_ = 0;
    size_t background_clear_ = 0;  // Pixels of the background that have been painted black once
    Overlay overlay_{};            // As drawn
    std::array<uint16_t, 256> palette_{};

    // The waterfall
    size_t newest_ = 0;  // Row of the ring
    size_t lines_ = 0;   // Valid ones, from the newest
    std::array<uint16_t, 4> filter_columns_{};
    size_t filter_count_ = 0;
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
