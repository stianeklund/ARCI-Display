// All the drawing into memory, and which parts of it make up the pictures on the screen. No ESP-IDF headers, so tests
// on the PC can use it. The pictures lie in PSRAM, where one large write disturbs the audio: so a tick writes at most
// kWriteBytesPerTick, what takes more is spread over ticks, and what was never written is never shown.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "sound_scope_types.h"
#include "spectrum.h"

namespace sound_scope {

// The nearest color the screen can show, as screen_color() of the theme takes it, so that both draw alike
constexpr uint16_t rgb565(uint32_t rgb) {
    const uint32_t r = ((rgb >> 16 & 255) * 31 + 127) / 255;
    const uint32_t g = ((rgb >> 8 & 255) * 63 + 127) / 255;
    const uint32_t b = ((rgb & 255) * 31 + 127) / 255;
    return static_cast<uint16_t>(r << 11 | g << 5 | b);
}
constexpr uint16_t kBlack = 0;
constexpr uint16_t kFillColor = rgb565(0x0c325c);
constexpr uint16_t kCurveColor = rgb565(0xa0d0ff);
// With a listening filter: the curve beside it, and the field that stands behind the curve inside
constexpr uint16_t kUnheardFillColor = rgb565(0x1b1d1f);
constexpr uint16_t kUnheardCurveColor = rgb565(0x474c52);
constexpr uint16_t kHeardFieldColor = rgb565(0x161c26);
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
    // The picture is of 32-bit pixels, each with one of the screen in its upper half and the one below that in its
    // lower half: half as many pixels to copy. The stride counts them. The rows, y, height and to_y are still in rows
    // of the screen, all even
    bool paired = false;
    bool operator==(const Blit &) const = default;
};

// The two parts of the picture, which are copied each on their own: the curve or the waveform changes much more
// often than the waterfall below it, and is much smaller
enum class Pane : uint8_t { kCurve, kWaterfall };
constexpr size_t kPanes = 2;

class View {
public:
    static constexpr int kMinWidth = 16;
    static constexpr int kMaxWidth = 1232;
    static constexpr int kMaxHeight = 389;  // The large one of the 1280x720 board without names of the F-keys
    static constexpr int kMaxCurveHeight = 88;  // The curve is a picture of its own, much lower than the whole
    static constexpr size_t kBackgroundPixels = size_t{kMaxWidth} * kMaxHeight;
    static constexpr size_t kCurvePixels = size_t{kMaxWidth} * kMaxCurveHeight;
    static constexpr int kWaveColumnWidth = 3;  // 2 pixels of bar and a gap
    static constexpr int kRowHz = 30;           // Rows a second of a fast waterfall, and its copies with a rapid one
    // Curves a second while the waterfall runs long, whose rows would make it seem to stand
    static constexpr int kLongCurveHz = 15;
    static_assert(kRowHz % kLongCurveHz == 0);
    // Of the waterfall, each row together with the one below it, and that twice. The waveform's black picture and its
    // ring lie at the end: they take less than the waterfall leaves free for each row of the curve
    static constexpr size_t kRingPixels = 4 * size_t{kMaxWidth} * kMaxHeight;
    // Lines that move through all of a waterfall, the waveform and a new row fit
    static constexpr size_t kWriteBytesPerTick = 44 * 1024;
    // Painting what is black takes much less: a tick is short, and the writes a second should not grow
    static constexpr size_t kPaintBytesPerTick = 16 * 1024;
    static constexpr size_t kMaxSamplesPerTick = 3072;  // 64 ms: what waited longer comes over several ticks
    static constexpr size_t kMaxPaneBlits = 2;
    // Of the noise by the peak of two lines, about 1 dB, taken off the rows. At the default contrast
    static constexpr int kPairRise = 5;
    // The same by the peak of four, which a slow waterfall takes. By Tuning::averaging: the more the lines are
    // averaged, the less two more of them add to the peak
    static constexpr std::array<int, 4> kFourRise = {13, 12, 11, 9};
    // The same of one line, which a rapid waterfall takes. By Tuning::averaging. Not averaged, its noise comes out up
    // to 1 dB darker than that of a fast one: nothing is added, which would paint silence
    static constexpr std::array<int, 4> kRapidRise = {0, 0, 2, 3};
    // The same with the finer bins, whose rows are one line, or two when slow, to be as dark as those. By
    // Tuning::averaging, which goes twice as far there for a line
    static constexpr std::array<int, 4> kFineRise = {0, 0, 2, 4};
    static constexpr std::array<int, 4> kFineSlowRise = {5, 7, 7, 7};
    // A row of Speed::Long is the mean power of so many finer lines: 3.75 rows a second
    static constexpr size_t kLongLines = 8;
    // Taken off them, about 1 to 2 dB, so that their noise is as dark as that of a fast row. By Tuning::averaging: the
    // more the lines are averaged, the lower the noise floor, which black is measured from
    static constexpr std::array<int, 4> kLongRise = {5, 7, 11, 12};

    // Kept by the caller, of the sizes above. They may hold anything
    struct Memory {
        uint16_t *background;  // Black and the lines: what shows where there is no sound yet
        uint16_t *curve;
        uint16_t *ring;  // kRingPixels
        int16_t *fft;    // kFinePoints, 16-byte aligned
    };

    void init(const Memory &memory, Transform transform, void *context);
    // The picture begins empty. False for a place that does not fit, or without a curve at an odd row
    bool open(const Place &place);

    // A tick: begin(), feed() for the new sound, finish(). After that take() is what there is to copy. While a copy
    // of the curve's pane is under way, there is no tick. While one of the waterfall is, finish() is told so: then
    // nothing is drawn into what it reads, and the new rows wait. The curve is drawn once for each row of the
    // waterfall, fast or slow, in the tick after it, and kLongCurveHz times a second while it runs long; the waveform
    // in its place at every tick
    void begin(const Look &look);
    void feed(std::span<const int16_t> sound);
    void finish(bool waterfall_copying = false);
    // The copies that make up a pane, none while there is nothing to show yet. Nothing of them lies in the rows that
    // Look says are covered, nor of the waterfall in the one above those when it is an even one. Returns how many
    size_t blits(Pane pane, std::span<Blit, kMaxPaneBlits> out) const;
    // The same, but none while the screen shows the pane as it is, and not the background where it is there already.
    // What is returned counts as shown from now on
    size_t take(Pane pane, std::span<Blit, kMaxPaneBlits> out);
    void show_anew();  // What is on the screen is lost
    bool rows_waiting() const { return waiting_count_ >= rows_per_copy(); }  // For the copy to end
    bool fine() const { return fine_; }  // The spectrum has the finer bins. For the tests

    // Bytes written into the pictures since begin()
    size_t written() const { return written_; }
    uint16_t color_of(uint8_t level) const { return palette_[level]; }  // In the waterfall

private:
    static constexpr size_t kHistory = 12;     // Lines, whose peak the curve shows: 200 ms
    // A row of the waterfall shows the peak of so many: 30 rows a second. A slow one takes twice as many, a rapid one
    // a single line. With the finer bins the lines come half as often, and both counts and that of the history are half
    static constexpr size_t kLinesPerRow = 2;
    // The finer bins, for a filter as narrow as this, in Hz, and until it is wider than the second: so that a filter
    // turned to and fro at the one does not change them each time
    static constexpr int kFineAtHz = 600, kCoarseAboveHz = 700;
    static constexpr size_t kWaiting = 8;      // Rows that wait for the waterfall's copy to end
    static constexpr size_t kRowsPerTick = 2;  // Which keeps a tick within what it may write
    static constexpr uint32_t kWaveColumnSamples = kInputHz / 60;

    // The colors of a column of the curve, by where it lies to the listening filter. kAll: there is none. A mark covers
    // all of its columns
    enum class Tint : uint8_t { kAll, kHeard, kUnheard, kPitch, kFilter, kTransmitFilter };
    // One column of the curve: the ground above top, the line down to bottom, the fill below
    struct Column {
        uint8_t top, bottom;
        Tint tint;
        bool operator==(const Column &) const = default;
    };
    // First of the two columns of each line, -1 for none
    struct Marks {
        int filter_low = -1, filter_high = -1, pitch = -1;
        bool operator==(const Marks &) const = default;
    };
    // The columns that the listening filter lets through, from first to before end. first -1: there is no filter
    struct Heard {
        int first = -1, end = -1;
    };
    // The lines in the background
    struct Overlay {
        int height = 0, curve_height = 0, width = 0;
        Marks marks;
        uint16_t filter_color = kFilterColor;
        bool operator==(const Overlay &) const = default;
    };
    // What the pane was made up of at the last take()
    struct Shown {
        std::array<Blit, kMaxPaneBlits> blits{};
        size_t count = 0;
        bool changed = true;  // Pixels of it were drawn anew
        bool lost = true;     // So were those of the background, or the screen has nothing of it any more
    };

    bool opened() const { return place_.area.width != 0; }
    // Two pixels of the waterfall, one above the other
    using Pair [[gnu::may_alias]] = uint32_t;
    static constexpr Pair pair_of(uint16_t upper, uint16_t lower) { return Pair{upper} << 16 | lower; }
    // The pairs of a row of the ring and the one below it. The pairs of the even rows lie one after the other, all of
    // them twice, and after them those of the odd rows: so from any row on, every other one is a picture of all
    size_t pair_line(size_t row) const { return row % 2 * waterfall_height() + row / 2; }
    Pair *pairs(size_t row) const {
        return reinterpret_cast<Pair *>(memory_.ring) + pair_line(row) * place_.area.width;
    }
    size_t to_second() const { return size_t(place_.area.width) * waterfall_height() / 2; }  // From the first of both
    // The waterfall begins and ends at an even row of the screen, for which the curve may be a row lower than the place
    // has it, and the last row of the area stays background
    int waterfall_height() const { return (place_.area.height - place_.curve_height) / 2 * 2; }
    // The waveform, which stands in the curve's place
    bool wave_shown() const;
    bool wave_covers() const;  // It can be shown, so the curve is hidden
    uint16_t filter_color() const { return look_.transmit ? kTransmitFilterColor : kFilterColor; }
    void changed(Pane pane) { shown_[static_cast<size_t>(pane)].changed = true; }
    void lose_shown();  // All of both panes is to be copied again
    int ring_width() const;  // In whole columns
    size_t black_pixels() const { return size_t(place_.area.width) * place_.curve_height; }
    uint16_t *wave_ring() const { return memory_.ring + kRingPixels - size_t(ring_width()) * place_.curve_height; }
    uint16_t *black() const { return wave_ring() - black_pixels(); }  // Shows where there is no column yet
    void apply(const Look &look);
    void update_overlay();  // The lines in the background follow marks_
    Marks marks_of(const Look &look) const;
    Heard columns_heard(const Look &look) const;
    void reset_spectrum(const Look &look);
    size_t lines_per_row() const { return fine_ ? kLinesPerRow / 2 : kLinesPerRow; }  // Fast
    // Rows that go into one copy of the waterfall. A copy takes long, so there are no more of them with rapid rows
    size_t rows_per_copy() const { return lines_per_row() / std::min(lines_per_row(), lines_of_row()); }
    size_t history_lines() const { return fine_ ? kHistory / 2 : kHistory; }
    void restart_sound(Source source);
    void reset_wave();
    void set_filter_columns(const Marks &marks, uint16_t color);
    void mark_line(size_t row, Pair *pixels);
    void add_line(const Spectrum::Line &line, const Spectrum::Line &shade);
    void clear_rows();  // The waterfall begins empty
    void add_row(const Spectrum::Line &line, int rise);
    size_t lines_of_row() const;  // At the speed of look_
    size_t lines_of_curve() const;
    int rise_of(Speed speed) const;
    void write_rows();
    void add_column(uint32_t peak);
    void paint(uint16_t *picture, size_t pixels, size_t &painted, uint16_t color);
    void draw_overlay(const Overlay &overlay, bool erase);
    void fill(int left, int top, int width, int height, uint16_t color);
    void update_heights();
    void update_tints();  // They follow marks_, columns_heard_ and look_
    Column target(int x) const;
    void draw_column(int x, const Column &next, bool all);
    void curve_tick();
    bool draw_curve();  // False when the tick could not take all of it
    size_t wave_blits(std::span<Blit> out) const;
    size_t whole_blits(Pane pane, std::span<Blit, kMaxPaneBlits> out) const;  // As if nothing were covered
    Blit background_blit(int top, int height) const;

    Memory memory_{};
    Spectrum spectrum_;
    Place place_{};
    Look look_{};
    bool narrow_ = false;  // The filter of look_, see kFineAtHz
    bool fine_ = false;    // The spectrum has the finer bins
    int fast_rise_ = kPairRise;     // Of a fast row, at the contrast and the averaging of look_
    int slow_rise_ = kFourRise[0];  // Of a slow one
    int rapid_rise_ = kRapidRise[0];  // Of a rapid one
    int long_rise_ = kLongRise[0];  // Of a long one
    bool fresh_ = true;  // Nothing of look_ is applied
    Marks marks_{};
    Heard columns_heard_{};  // Not in marks_: the background and the waterfall know nothing of it
    size_t written_ = 0;
    size_t background_painted_ = 0;  // Pixels of the background that have been painted black once
    size_t black_painted_ = 0;       // The same of black(), anew after each open()
    Overlay overlay_{};              // As drawn
    std::array<Shown, kPanes> shown_{};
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
    Spectrum::Line row_{};  // The peak of the lines that the next row is made of; a long one is the spectrum's mean
    size_t row_lines_ = 0;
    std::array<Spectrum::Line, kWaiting> waiting_{};  // Rows that are not written yet, from waiting_first_
    // What their noise is that of: a row begun slow has more lines than a fast one, also when the speed is fast by now
    std::array<Speed, kWaiting> waiting_as_{};
    size_t waiting_first_ = 0;
    size_t waiting_count_ = 0;

    // The curve
    std::array<Spectrum::Line, kHistory> history_{};
    size_t history_next_ = 0;
    bool heard_ = false;  // A line since the reset
    size_t curve_lines_ = 0;   // Since the last curve was due
    bool curve_next_ = false;  // One is due of the lines of this tick: its heights are made now
    bool curve_due_ = false;   // Its pixels are to be drawn
    bool heights_old_ = false;
    std::array<uint8_t, kMaxWidth> height_{};
    std::array<uint8_t, kMaxWidth> peak_{};  // Scratch of update_heights()
    std::array<Tint, kMaxWidth> tint_{};
    std::array<Column, kMaxWidth> drawn_{};
    int known_ = 0;  // Columns from the left whose picture is drawn_
    int cursor_ = 0;
    int stale_ = 0;  // Columns to draw anew before the curve may be seen, after a new start while it was covered
    bool curve_now_ = true;  // Something of it must be seen at once

    // The waveform
    size_t column_next_ = 0;
    size_t columns_ = 0;  // Valid ones, to the newest
    uint32_t column_peak_ = 0;
    uint32_t column_samples_ = 0;
};

}  // namespace sound_scope
