#include "scope_view.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace sound_scope {
namespace {

constexpr int kWaveFullPeak = 19660;  // 0.6 of full scale fills the height
constexpr int kWaveMinBar = 2;        // Silence is a thin line in the middle
constexpr int kSmooth = 2;            // Pixels to each side, for the curve

struct Stop {
    int at, r, g, b;
};
using Stops = std::array<Stop, 5>;
// Black, deep, the colour, pale, white. Both as bright at each step
constexpr Stops kReceiveStops = {
    {{0, 0, 0, 0}, {64, 0x08, 0x1c, 0x60}, {128, 0x1a, 0x86, 0xe8}, {192, 0xb0, 0xd8, 0xff}, {255, 255, 255, 255}}};
constexpr Stops kTransmitStops = {
    {{0, 0, 0, 0}, {64, 0x60, 0x0e, 0x0a}, {128, 0xff, 0x42, 0x32}, {192, 0xff, 0xc4, 0xbc}, {255, 255, 255, 255}}};

void make_palette(std::array<uint16_t, 256> &palette, const Stops &stops) {
    size_t s = 0;
    for (int i = 0; i < 256; ++i) {
        if (i > stops[s + 1].at) {
            ++s;
        }
        const Stop &a = stops[s];
        const Stop &b = stops[s + 1];
        const auto mix = [&](int from, int to) { return from + (to - from) * (i - a.at) / (b.at - a.at); };
        palette[i] = rgb565(static_cast<uint32_t>(mix(a.r, b.r) << 16 | mix(a.g, b.g) << 8 | mix(a.b, b.b)));
    }
}

// Between two bins, part in 1/256
uint8_t between(const Spectrum::Line &line, uint16_t bin, uint8_t part) {
    return static_cast<uint8_t>(line[bin] + (((line[bin + 1] - line[bin]) * part) >> 8));
}

int low_of(const Look &look) {
    return std::clamp(look.low_hz, 0, kMaxHz - 1);
}
int high_of(const Look &look) {
    return std::clamp(look.high_hz, low_of(look) + 1, kMaxHz);
}

bool fits(const Area &area, int max_width, int max_height) {
    return area.width == 0 || (area.width >= View::kMinWidth && area.width <= max_width && area.height >= 4 &&
                               area.height <= max_height);
}

}  // namespace

void View::init(const Memory &memory, Transform transform, void *context) {
    memory_ = memory;
    spectrum_.init(memory.fft, transform, context);
    make_palette(palettes_[0], kReceiveStops);
    make_palette(palettes_[1], kTransmitStops);
    background_painted_ = 0;
    empty_wave_painted_ = 0;
    overlay_ = {};
    places_ = {};
}

bool View::open(const Places &places) {
    const bool good = fits(places.spectrum, kMaxWidth, kMaxHeight) && places.curve_height >= 0 &&
                      places.curve_height <= places.spectrum.height &&
                      fits(places.wave, kMaxWaveWidth, kMaxWaveHeight);
    places_ = good ? places : Places{};
    fresh_ = true;
    known_ = 0;
    cursor_ = 0;
    lines_ = 0;
    columns_ = 0;
    return good;
}

void View::begin(const Look &look) {
    written_ = 0;
    if (fresh_ || look != look_) {
        apply(look);
    }
}

void View::apply(const Look &look) {
    if (look.wave && (fresh_ || !look_.wave)) {
        reset_wave();
    }
    if (has_spectrum()) {
        const Marks marks = marks_of(look);
        const bool rescaled = fresh_ || low_of(look) != low_of(look_) || high_of(look) != high_of(look_);
        if (rescaled) {
            reset_spectrum(look);
        } else if (look.source != look_.source) {
            restart_sound(look.source);
        }
        set_filter_columns(marks, look.transmit ? kTransmitFilterColor : kFilterColor);
        marks_ = marks;
    }
    look_ = look;
    fresh_ = false;
}

View::Marks View::marks_of(const Look &look) const {
    const int low = low_of(look);
    const int span = high_of(look) - low;
    const auto column = [&](int hz) {
        if (hz < low || hz > low + span) {
            return -1;
        }
        const int x = ((hz - low) * (places_.spectrum.width - 1) + span / 2) / span;
        return std::clamp(x - 1, 0, places_.spectrum.width - 2);
    };
    return {.filter_low = column(look.filter_low_hz),
            .filter_high = column(look.filter_high_hz),
            .pitch = column(look.pitch_hz)};
}

void View::reset_spectrum(const Look &look) {
    const int low = low_of(look);
    const int span = high_of(look) - low;
    spectrum_.set_scale(low, low + span);
    const uint64_t last = places_.spectrum.width - 1;
    for (int x = 0; x < places_.spectrum.width; ++x) {
        const uint64_t hz_times_last = low * last + static_cast<uint64_t>(x) * span;
        const auto bin_q8 = static_cast<uint32_t>(hz_times_last * kFftPoints * 256 / (last * kRateHz));
        bin_[x] = static_cast<uint16_t>(bin_q8 >> 8);
        part_[x] = static_cast<uint8_t>(bin_q8 & 0xff);
    }
    restart_sound(look.source);
    newest_ = 0;
    lines_ = 0;
}

// The curve begins anew; the lines of the waterfall stay
void View::restart_sound(Source source) {
    spectrum_.set_source(source);
    for (Spectrum::Line &line : history_) {
        line.fill(0);
    }
    history_next_ = 0;
    height_.fill(0);
    heard_ = false;
    heights_old_ = false;
}

void View::reset_wave() {
    column_next_ = 0;
    columns_ = 0;
    column_peak_ = 0;
    column_samples_ = 0;
}

// The lines already in the waterfall follow. Where they move, what they covered is put back first
void View::set_filter_columns(const Marks &marks, uint16_t color) {
    std::array<uint16_t, 4> columns{};
    size_t count = 0;
    for (const int first : {marks.filter_low, marks.filter_high}) {
        for (int x = first; first >= 0 && x < first + 2; ++x) {
            if (std::find(columns.begin(), columns.begin() + count, x) == columns.begin() + count) {
                columns[count++] = static_cast<uint16_t>(x);
            }
        }
    }
    const bool moved = count != filter_count_ || columns != filter_columns_;
    if (!moved && color == filter_color_) {
        return;
    }
    filter_color_ = color;
    const size_t height = waterfall_height();
    const size_t width = places_.spectrum.width;
    if (moved) {
        for (size_t i = 0; i < lines_; ++i) {
            const size_t row = (newest_ + i) % height;
            uint16_t *first = memory_.ring + row * width;
            for (size_t k = 0; k < filter_count_; ++k) {
                first[filter_columns_[k]] = first[height * width + filter_columns_[k]] = under_filter_[row][k];
            }
            written_ += filter_count_ * 2 * sizeof(uint16_t);
        }
        filter_columns_ = columns;
        filter_count_ = count;
    }
    for (size_t i = 0; i < lines_; ++i) {
        const size_t row = (newest_ + i) % height;
        uint16_t *first = memory_.ring + row * width;
        if (moved) {
            mark_line(row, first);
        }
        for (size_t k = 0; k < filter_count_; ++k) {
            first[filter_columns_[k]] = first[height * width + filter_columns_[k]] = filter_color_;
        }
        written_ += filter_count_ * 2 * sizeof(uint16_t);
    }
}

void View::mark_line(size_t row, uint16_t *pixels) {
    for (size_t k = 0; k < filter_count_; ++k) {
        under_filter_[row][k] = pixels[filter_columns_[k]];
        pixels[filter_columns_[k]] = filter_color_;
    }
}

void View::feed(std::span<const int16_t> sound) {
    if (wave_shown()) {
        for (const int16_t sample : sound) {
            column_peak_ = std::max<uint32_t>(column_peak_, std::abs(int{sample}));
            if (++column_samples_ == kWaveColumnSamples) {
                add_column(column_peak_);
                column_peak_ = 0;
                column_samples_ = 0;
            }
        }
    }
    if (has_spectrum()) {
        while (spectrum_.feed(sound)) {
            add_line(spectrum_.line());
        }
    }
}

// Into the curve's history and on top of the waterfall
void View::add_line(const Spectrum::Line &line) {
    history_[history_next_] = line;
    history_next_ = (history_next_ + 1) % kHistory;
    heard_ = true;
    heights_old_ = true;

    const size_t height = waterfall_height();
    if (height == 0) {
        return;
    }
    const size_t width = places_.spectrum.width;
    newest_ = (newest_ + height - 1) % height;
    uint16_t *row = memory_.ring + newest_ * width;
    const std::array<uint16_t, 256> &palette = palettes_[look_.transmit];
    for (size_t x = 0; x < width; ++x) {
        row[x] = palette[between(line, bin_[x], part_[x])];
    }
    mark_line(newest_, row);
    std::memcpy(row + height * width, row, width * sizeof(uint16_t));
    lines_ = std::min(lines_ + 1, height);
    written_ += 2 * width * sizeof(uint16_t);
}

// On the right of the wave
void View::add_column(uint32_t peak) {
    const int height = places_.wave.height;
    const size_t columns = (places_.wave.width + kWaveColumnWidth - 1) / kWaveColumnWidth;
    const size_t ring = columns * kWaveColumnWidth;
    const int bar = std::clamp<int>((peak * height + kWaveFullPeak / 2) / kWaveFullPeak, kWaveMinBar, height);
    const int top = (height - bar) / 2;
    uint16_t *row = memory_.wave + column_next_ * kWaveColumnWidth;
    for (int y = 0; y < height; ++y, row += 2 * ring) {
        const uint16_t color = y >= top && y < top + bar ? kWaveColor : kPanelColor;
        for (int i = 0; i < kWaveColumnWidth; ++i) {
            row[i] = row[ring + i] = i < kWaveColumnWidth - 1 ? color : kPanelColor;
        }
    }
    column_next_ = (column_next_ + 1) % columns;
    columns_ = std::min(columns_ + 1, columns);
    written_ += 2 * size_t{kWaveColumnWidth} * height * sizeof(uint16_t);
}

// As much of a picture as the tick may still write
void View::paint(uint16_t *picture, size_t pixels, size_t &painted, uint16_t color) {
    const size_t room = written_ < kWriteBytesPerTick ? (kWriteBytesPerTick - written_) / sizeof(uint16_t) : 0;
    const size_t count = std::min(pixels - painted, room);
    std::fill_n(picture + painted, count, color);
    painted += count;
    written_ += count * sizeof(uint16_t);
}

void View::fill(int left, int top, int width, int height, uint16_t color) {
    for (int y = top; y < top + height; ++y) {
        std::fill_n(memory_.background + size_t{kMaxWidth} * y + left, width, color);
    }
    written_ += size_t{sizeof(uint16_t)} * width * height;
}

void View::draw_overlay(const Overlay &overlay, bool erase) {
    const auto color = [erase](uint16_t drawn) { return erase ? kBlack : drawn; };
    if (overlay.curve_height > 0) {
        fill(0, overlay.curve_height - 1, overlay.width, 1, color(kRuleColor));
    }
    for (const int x : {overlay.marks.filter_low, overlay.marks.filter_high}) {
        if (x >= 0) {
            fill(x, 0, 2, overlay.height, color(overlay.filter_color));
        }
    }
    if (overlay.marks.pitch >= 0) {
        fill(overlay.marks.pitch, 0, 2, overlay.curve_height, color(kPitchColor));
    }
}

void View::update_heights() {
    Spectrum::Line peak{};
    for (const Spectrum::Line &line : history_) {
        for (size_t k = 0; k < kBins; ++k) {
            peak[k] = std::max(peak[k], line[k]);
        }
    }
    const int width = places_.spectrum.width;
    for (int x = 0; x < width; ++x) {
        peak_[x] = between(peak, bin_[x], part_[x]);
    }
    const int full = std::max(0, places_.curve_height - 3);  // Above the 2 px line and the baseline
    for (int x = 0; x < width; ++x) {
        const int from = std::max(0, x - kSmooth);
        const int to = std::min(width - 1, x + kSmooth);
        int sum = 0;
        for (int i = from; i <= to; ++i) {
            sum += peak_[i];
        }
        height_[x] = static_cast<uint8_t>((sum / (to - from + 1) * full + 127) / 255);
    }
}

uint16_t View::mark_at(int x) const {
    const auto on = [x](int first) { return first >= 0 && x >= first && x < first + 2; };
    if (on(marks_.pitch)) {
        return kPitchColor;
    }
    return on(marks_.filter_low) || on(marks_.filter_high) ? filter_color_ : 0;
}

View::Column View::target(int x) const {
    const int baseline = places_.curve_height - 1;
    Column column = {static_cast<uint8_t>(baseline), static_cast<uint8_t>(baseline), mark_at(x), look_.transmit};
    if (heard_ && places_.curve_height >= 4) {
        // The line reaches to its left neighbour, so that it has no gaps where it is steep
        const int here = places_.curve_height - 3 - height_[x];
        const int left = x > 0 ? places_.curve_height - 3 - height_[x - 1] : here;
        column.top = static_cast<uint8_t>(std::min(here, left));
        column.bottom = static_cast<uint8_t>(std::max(here, left) + 2);
    }
    return column;
}

// Writes the pixels that differ from the column as it is, or all of it when that is not known
void View::draw_column(int x, const Column &next, bool all) {
    const Column old = drawn_[x];
    const int height = places_.curve_height;
    const auto color = [height](const Column &column, int y) -> uint16_t {
        if (column.mark != 0) {
            return column.mark;
        }
        if (y < column.top) {
            return kBlack;
        }
        if (y < column.bottom) {
            return column.transmit ? kTransmitCurveColor : kCurveColor;
        }
        if (y == height - 1) {
            return kRuleColor;
        }
        return column.transmit ? kTransmitFillColor : kFillColor;
    };
    int from = 0;
    int to = height;
    if (!all && old.mark == next.mark && old.transmit == next.transmit) {
        from = std::min(old.top, next.top);
        to = std::max(old.bottom, next.bottom);
    }
    for (int y = from; y < to; ++y) {
        const uint16_t pixel = color(next, y);
        if (all || pixel != color(old, y)) {
            memory_.curve[static_cast<size_t>(y) * places_.spectrum.width + x] = pixel;
            written_ += sizeof(uint16_t);
        }
    }
    drawn_[x] = next;
}

// As many columns as the tick may still write, going round
void View::draw_curve() {
    const int width = places_.spectrum.width;
    const size_t most = places_.curve_height * sizeof(uint16_t);  // Of one column
    for (; known_ < width && written_ + most <= kWriteBytesPerTick; ++known_) {
        draw_column(known_, target(known_), true);
    }
    for (int i = 0; known_ == width && i < width && written_ + most <= kWriteBytesPerTick; ++i) {
        const Column next = target(cursor_);
        if (next != drawn_[cursor_]) {
            draw_column(cursor_, next, false);
        }
        cursor_ = (cursor_ + 1) % width;
    }
}

void View::finish() {
    if (has_spectrum() && background_painted_ == kBackgroundPixels) {
        const Overlay wanted = {.height = places_.spectrum.height,
                                .curve_height = places_.curve_height,
                                .width = places_.spectrum.width,
                                .marks = marks_,
                                .filter_color = filter_color_};
        if (wanted != overlay_) {
            Overlay recoloured = overlay_;
            recoloured.filter_color = wanted.filter_color;
            if (recoloured != wanted) {
                draw_overlay(overlay_, true);
            }
            draw_overlay(wanted, false);
            overlay_ = wanted;
        }
        if (places_.curve_height > 0) {
            if (heights_old_) {
                update_heights();
                heights_old_ = false;
            }
            draw_curve();
        }
    }
    // The empty wave before the background: it is small
    if (wave_shown()) {
        paint(memory_.wave + kWaveRingPixels, kWavePixels - kWaveRingPixels, empty_wave_painted_, kPanelColor);
    }
    if (has_spectrum()) {
        paint(memory_.background, kBackgroundPixels, background_painted_, kBlack);
    }
}

size_t View::blits(std::array<Blit, kMaxBlits> &out) const {
    if (fresh_) {
        return 0;
    }
    const size_t count = spectrum_blits(out);
    return count + wave_blits(std::span(out).subspan(count));
}

size_t View::spectrum_blits(std::span<Blit> out) const {
    if (!has_spectrum() || background_painted_ < kBackgroundPixels || overlay_.width == 0) {
        return 0;
    }
    size_t count = 0;
    const Area &area = places_.spectrum;
    const int width = area.width;
    const auto background = [&](int top, int high) {
        out[count++] = {memory_.background, kMaxWidth, kMaxHeight, 0, top, width, high, area.left, area.top + top};
    };

    const int curve = places_.curve_height;
    const int waterfall = waterfall_height();
    const int lines = static_cast<int>(lines_);
    const bool curve_ready = curve == 0 || known_ == width;
    if (!curve_ready && lines == 0) {
        background(0, area.height);
        return count;
    }
    if (curve > 0) {
        if (curve_ready) {
            out[count++] = {memory_.curve, width, curve, 0, 0, width, curve, area.left, area.top};
        } else {
            background(0, curve);
        }
    }
    if (lines > 0) {
        out[count++] = {memory_.ring, width,     2 * waterfall, 0,
                        static_cast<int>(newest_), width, lines, area.left, area.top + curve};
    }
    if (lines < waterfall) {
        background(curve + lines, waterfall - lines);
    }
    return count;
}

size_t View::wave_blits(std::span<Blit> out) const {
    constexpr size_t kEmptyPixels = kWavePixels - kWaveRingPixels;
    if (!wave_shown() || empty_wave_painted_ < kEmptyPixels) {
        return 0;
    }
    size_t count = 0;
    const Area &area = places_.wave;
    const int ring = (area.width + kWaveColumnWidth - 1) / kWaveColumnWidth * kWaveColumnWidth;
    const int valid = std::min(static_cast<int>(columns_) * kWaveColumnWidth, area.width);
    if (valid < area.width) {
        out[count++] = {memory_.wave + kWaveRingPixels, kMaxWaveWidth, kMaxWaveHeight, 0,        0,
                        area.width - valid,             area.height,   area.left,      area.top};
    }
    if (valid > 0) {
        // The window ends behind the newest column
        const int offset = (static_cast<int>(column_next_) * kWaveColumnWidth + ring - area.width) % ring;
        out[count++] = {memory_.wave,
                        2 * ring,
                        area.height,
                        offset + area.width - valid,
                        0,
                        valid,
                        area.height,
                        area.left + area.width - valid,
                        area.top};
    }
    return count;
}

}  // namespace sound_scope
