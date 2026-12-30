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

// The nearest colour the screen can show, as screen_color() of the theme takes it, so that both draw alike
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
constexpr uint16_t kTransmitFilterColor = rgb565(0x6a6d73);
constexpr uint16_t kWaveColor = rgb565(0xff4232);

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
    static constexpr int kMaxHeight = 290;
    static constexpr int kMaxCurveHeight = 88;  // The curve is a picture of its own, much lower than the whole
    static constexpr size_t kBackgroundPixels = size_t{kMaxWidth} * kMaxHeight;
    static constexpr size_t kCurvePixels = size_t{kMaxWidth} * kMaxCurveHeight;
    static constexpr int kWaveColumnWidth = 3;  // 2 pixels of bar and a gap
    // Of the waterfall, with each line twice. The waveform's black picture and its ring lie at the end: together they
    // are a pixel wider than two lines of the waterfall, so there is one more pixel for each row of the curve
    static constexpr size_t kRingPixels = 2 * size_t{kMaxWidth} * kMaxHeight + kMaxCurveHeight;
    static constexpr size_t kWriteBytesPerTick = 32 * 1024;
    static constexpr size_t kMaxSamplesPerTick = 3072;  // More would be more lines than a tick may write
    static constexpr size_t kMaxBlits = 4;              // Two for the waveform or one for the curve, two below

    // Kept by the caller, of the sizes above. They may hold anything
    struct Memory {
        uint16_t *background;  // Black and the lines: what shows where there is no sound yet
        uint16_t *curve;
        uint16_t *ring;  // kRingPixels
        int16_t *fft;    // kFftPoints, 16-byte aligned
    };

    void init(const Memory &memory, Transform transform, void *context);
    // The picture begins empty. False for a place that does not fit
    bool open(const Place &place);

    // A tick: begin(), feed() for the new sound, finish(). After that blits() is what there is to show
    void begin(const Look &look);
    void feed(std::span<const int16_t> sound);
    void finish();
    // Returns how many of them make up the picture, 0 while there is nothing to show yet
    size_t blits(std::array<Blit, kMaxBlits> &out) const;

    // Bytes written into the pictures since begin()
    size_t written() const { return written_; }

private:
    static constexpr size_t kHistory = 6;  // Lines, whose peak the curve shows
    static constexpr uint32_t kWaveColumnSamples = kInputHz / 60;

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
        Marks marks;
        uint16_t filter_color = kFilterColor;
        bool operator==(const Overlay &) const = default;
    };

    bool opened() const { return place_.area.width != 0; }
    int waterfall_height() const { return place_.area.height - place_.curve_height; }
    // The waveform, which stands in the curve's place
    bool wave_shown() const;
    int ring_width() const;  // In whole columns
    size_t black_pixels() const { return size_t(place_.area.width) * place_.curve_height; }
    uint16_t *wave_ring() const { return memory_.ring + kRingPixels - size_t(ring_width()) * place_.curve_height; }
    uint16_t *black() const { return wave_ring() - black_pixels(); }  // Shows where there is no column yet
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
    size_t wave_blits(std::span<Blit> out) const;

    Memory memory_{};
    Spectrum spectrum_;
    Place place_{};
    Look look_{};
    bool fresh_ = true;  // Nothing of look_ is applied
    Marks marks_{};
    size_t written_ = 0;
    size_t background_painted_ = 0;  // Pixels of the background that have been painted black once
    size_t black_painted_ = 0;       // The same of black(), anew after each open()
    Overlay overlay_{};              // As drawn
    std::array<uint16_t, 256> palette_{};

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
    int stale_ = 0;  // Columns to draw anew before the curve may be seen, after a new start while it was covered

    // The waveform
    size_t column_next_ = 0;
    size_t columns_ = 0;  // Valid ones, to the newest
    uint32_t column_peak_ = 0;
    uint32_t column_samples_ = 0;
};

}  // namespace sound_scope
