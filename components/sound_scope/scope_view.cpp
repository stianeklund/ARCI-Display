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
// Black, deep, the color, pale, white
constexpr std::array<Stop, 5> kBlue = {
    {{0, 0, 0, 0}, {64, 0x08, 0x1c, 0x60}, {128, 0x1a, 0x86, 0xe8}, {192, 0xb0, 0xd8, 0xff}, {255, 255, 255, 255}}};
// Black, dark blue, which the noise is, blue, pale yellow, yellow, orange, orange-red
constexpr std::array<Stop, 9> kClassic = {{{0, 0, 0, 0},
                                           {24, 0x00, 0x08, 0x40},
                                           {84, 0x04, 0x18, 0x6c},
                                           {118, 0x10, 0x40, 0xb8},
                                           {150, 0x30, 0x80, 0xf0},
                                           {178, 0xd0, 0xd8, 0x90},
                                           {202, 0xff, 0xe8, 0x20},
                                           {230, 0xff, 0x90, 0x10},
                                           {255, 0xff, 0x30, 0x10}}};

void make_palette(Colors colors, std::array<uint16_t, 256> &palette) {
    const std::span<const Stop> stops =
        colors == Colors::Classic ? std::span<const Stop>(kClassic) : std::span<const Stop>(kBlue);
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

// Of a column of the curve, by View::Tint
struct Shades {
    uint16_t above, line, fill, rule;
};
constexpr Shades mark(uint16_t color) {
    return {color, color, color, color};
}
constexpr std::array<Shades, 6> kShades = {{{kBlack, kCurveColor, kFillColor, kRuleColor},
                                            {kHeardFieldColor, kCurveColor, kFillColor, kRuleColor},
                                            {kBlack, kUnheardCurveColor, kUnheardFillColor, kRuleColor},
                                            mark(kPitchColor),
                                            mark(kFilterColor),
                                            mark(kTransmitFilterColor)}};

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

}  // namespace

void View::init(const Memory &memory, Transform transform, void *context) {
    memory_ = memory;
    spectrum_.init(memory.fft, transform, context);
    make_palette(Colors::Blue, palette_);  // For color_of() before the first look
    background_painted_ = 0;
    overlay_ = {};
    place_ = {};
}

bool View::open(const Place &place) {
    const Area &area = place.area;
    const bool good = area.width >= kMinWidth && area.width <= kMaxWidth && area.height >= 4 &&
                      area.height <= kMaxHeight && place.curve_height >= area.top % 2 &&
                      place.curve_height <= area.height && place.curve_height <= kMaxCurveHeight;
    place_ = good ? place : Place{};
    if ((place_.area.top + place_.curve_height) % 2 != 0) {
        --place_.curve_height;  // See waterfall_height()
    }
    fresh_ = true;
    known_ = 0;
    cursor_ = 0;
    stale_ = 0;
    lines_ = 0;
    columns_ = 0;
    black_painted_ = 0;
    waiting_count_ = 0;
    show_anew();
    return good;
}

void View::begin(const Look &look) {
    written_ = 0;
    if (opened() && (fresh_ || look != look_)) {
        apply(look);
    }
}

void View::apply(const Look &look) {
    if (look.wave && (fresh_ || !look_.wave)) {
        reset_wave();
    }
    const int passband = look.passband_high_hz - look.passband_low_hz;
    narrow_ = look.passband_low_hz >= 0 && passband > 0 && passband <= (narrow_ ? kCoarseAboveHz : kFineAtHz);
    const bool fine = narrow_ || look.tuning.speed == Speed::Long;
    const bool rescaled =
        fresh_ || fine != fine_ || low_of(look) != low_of(look_) || high_of(look) != high_of(look_) ||
        look.mirrored != look_.mirrored;
    fine_ = fine;
    const bool new_speed = fresh_ || look.tuning.speed != look_.tuning.speed;
    const bool restarted = rescaled || look.source != look_.source;
    if (rescaled) {
        reset_spectrum(look);
    } else if (restarted) {
        restart_sound(look.source);
    }
    if (look.covered_rows < look_.covered_rows) {
        show_anew();  // LVGL has drawn there, also when the rows were covered again before a copy
    }
    // Only a change while both are known. The first report is not one, and a new scale has no noise yet
    if (!fresh_ && look.af_gain != look_.af_gain && look.af_gain >= 0 && look_.af_gain >= 0) {
        spectrum_.follow_fast();
    }
    // A long row is made of other lines: what was begun of one is not taken into the next
    if ((look.tuning.speed == Speed::Long) != (look_.tuning.speed == Speed::Long)) {
        row_.fill(0);
        row_lines_ = 0;
        curve_lines_ = 0;
    }
    // Two sorts of colors would stand in one waterfall for a minute
    if (fresh_ || look.tuning.colors != look_.tuning.colors) {
        make_palette(look.tuning.colors, palette_);
        clear_rows();
    }
    // Not for a line that moves, which is all that changes at most ticks while the filter is turned
    if (restarted || look.transmit != look_.transmit || look.tuning != look_.tuning ||
        look.passband_low_hz != look_.passband_low_hz || look.passband_high_hz != look_.passband_high_hz) {
        spectrum_.set_tuning(look);
    }
    // What the peak of some lines puts on the noise stays as many dB, however many dB the colors span
    const int range = range_db(look.tuning.contrast);
    const auto at_contrast = [range](int rise) { return (rise * range_db(Tuning{}.contrast) + range / 2) / range; };
    const size_t averaging = std::min<size_t>(look.tuning.averaging, kFourRise.size() - 1);
    fast_rise_ = at_contrast(fine_ ? kFineRise[averaging] : kPairRise);
    slow_rise_ = at_contrast(fine_ ? kFineSlowRise[averaging] : kFourRise[averaging]);
    long_rise_ = at_contrast(kLongRise[averaging]);
    rapid_rise_ = at_contrast(kRapidRise[averaging]);
    // A covered curve still holds what was heard before: all of it is drawn anew before it is seen again
    if (restarted && (look_.wave || look.wave)) {
        stale_ = place_.area.width;
    }
    marks_ = marks_of(look);
    columns_heard_ = columns_heard(look);
    look_ = look;
    update_tints();
    // The curve is due with the second row of a rapid copy, so that the two copies do not start together
    if ((restarted || new_speed) && look.tuning.speed == Speed::Rapid) {
        curve_lines_ = waiting_count_ % rows_per_copy();
    }
    fresh_ = false;
    curve_now_ = true;  // Another scale, or a line or a listening edge that follows the knob
}

View::Marks View::marks_of(const Look &look) const {
    const int low = low_of(look);
    const int span = high_of(look) - low;
    const auto column = [&](int hz) {
        if (hz < low || hz > low + span) {
            return -1;
        }
        const int x = ((hz - low) * (place_.area.width - 1) + span / 2) / span;
        const int first = std::clamp(x - 1, 0, place_.area.width - 2);
        return look.mirrored ? place_.area.width - 2 - first : first;
    };
    return {.filter_low = column(look.line_low_hz),
            .filter_high = column(look.line_high_hz),
            .pitch = column(look.pitch_hz)};
}

// The microphone is not filtered. In CW the sound stays that of the radio, and so does what is heard of it
View::Heard View::columns_heard(const Look &look) const {
    if (look.source != Source::Radio || look.heard_low_hz < 0 || look.heard_high_hz < 0) {
        return {};
    }
    const int low = low_of(look);
    const int span = high_of(look) - low;
    if (look.heard_high_hz < low || look.heard_low_hz > low + span) {
        return {0, 0};
    }
    // The column nearest to each edge, as for the lines. An edge outside the scale is at its end
    const auto column = [&](int hz) {
        return (std::clamp(hz - low, 0, span) * (place_.area.width - 1) + span / 2) / span;
    };
    const Heard heard = {column(look.heard_low_hz), column(look.heard_high_hz) + 1};
    if (look.mirrored) {
        return {place_.area.width - heard.end, place_.area.width - heard.first};
    }
    return heard;
}

void View::reset_spectrum(const Look &look) {
    const int low = low_of(look);
    const int span = high_of(look) - low;
    spectrum_.set_scale(low, low + span, fine_);
    const uint64_t last = place_.area.width - 1;
    for (int x = 0; x < place_.area.width; ++x) {
        const uint64_t hz_times_last = low * last + (look.mirrored ? last - x : x) * span;
        const auto bin_q8 = static_cast<uint32_t>(hz_times_last * spectrum_.points() * 256 / (last * kRateHz));
        bin_[x] = static_cast<uint16_t>(bin_q8 >> 8);
        part_[x] = static_cast<uint8_t>(bin_q8 & 0xff);
    }
    restart_sound(look.source);
    clear_rows();
}

void View::clear_rows() {
    newest_ = 0;
    lines_ = 0;
    waiting_count_ = 0;  // Rows of the old scale or colors
    row_.fill(0);
    row_lines_ = 0;
    curve_lines_ = 0;  // In step with the rows
    changed(Pane::kWaterfall);
}

// The curve begins anew; the lines of the waterfall stay
void View::restart_sound(Source source) {
    spectrum_.set_source(source);
    for (Spectrum::Line &line : history_) {
        line.fill(0);
    }
    history_next_ = 0;
    row_.fill(0);
    row_lines_ = 0;
    curve_lines_ = 0;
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
    if (lines_ > 0 && (count > 0 || filter_count_ > 0)) {
        changed(Pane::kWaterfall);
    }
    const size_t height = waterfall_height();
    if (moved) {
        for (size_t i = 0; i < lines_; ++i) {
            const size_t row = (newest_ + i) % height;
            const size_t below = (row + 1) % height;
            Pair *first = pairs(row);
            for (size_t k = 0; k < filter_count_; ++k) {
                first[filter_columns_[k]] = first[to_second() + filter_columns_[k]] =
                    pair_of(under_filter_[row][k], i + 1 < lines_ ? under_filter_[below][k] : kBlack);
            }
            written_ += filter_count_ * 2 * sizeof(Pair);
        }
        filter_columns_ = columns;
        filter_count_ = count;
    }
    for (size_t i = 0; i < lines_; ++i) {
        const size_t row = (newest_ + i) % height;
        Pair *first = pairs(row);
        if (moved) {
            mark_line(row, first);
        }
        for (size_t k = 0; k < filter_count_; ++k) {
            first[filter_columns_[k]] = first[to_second() + filter_columns_[k]] = pair_of(filter_color_, filter_color_);
        }
        written_ += filter_count_ * 2 * sizeof(Pair);
    }
}

// The row below has the lines too, also when it is only black yet
void View::mark_line(size_t row, Pair *pixels) {
    for (size_t k = 0; k < filter_count_; ++k) {
        under_filter_[row][k] = static_cast<uint16_t>(pixels[filter_columns_[k]] >> 16);
        pixels[filter_columns_[k]] = pair_of(filter_color_, filter_color_);
    }
}

bool View::wave_shown() const {
    return look_.wave && place_.curve_height >= kWaveMinBar;
}

bool View::wave_covers() const {
    return wave_shown() && black_painted_ == black_pixels();
}

int View::ring_width() const {
    return (place_.area.width + kWaveColumnWidth - 1) / kWaveColumnWidth * kWaveColumnWidth;
}

void View::feed(std::span<const int16_t> sound) {
    if (!opened()) {
        return;
    }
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
    while (spectrum_.feed(sound)) {
        add_line(spectrum_.line(), spectrum_.shade());
    }
}

size_t View::lines_of_row() const {
    switch (look_.tuning.speed) {
        case Speed::Long: return kLongLines;
        case Speed::Slow: return 2 * lines_per_row();
        case Speed::Rapid: return 1;
        case Speed::Fast: break;
    }
    return lines_per_row();
}

int View::rise_of(Speed speed) const {
    switch (speed) {
        case Speed::Long: return long_rise_;
        case Speed::Slow: return slow_rise_;
        case Speed::Rapid: return rapid_rise_;
        case Speed::Fast: break;
    }
    return fast_rise_;
}

// With the rows, fast or slow. Long rows come too seldom for a curve, and rapid ones more often than it has to
size_t View::lines_of_curve() const {
    if (look_.tuning.speed == Speed::Long) {
        return lines_per_row() * (kRowHz / kLongCurveHz);
    }
    return std::max(lines_of_row(), lines_per_row());
}

// Into the curve's history, and with every other line a row is due on top of the waterfall, when it is slow with every
// fourth, when it is long with every eighth, and when it is rapid with each. A line of the finer bins stands for two
void View::add_line(const Spectrum::Line &line, const Spectrum::Line &shade) {
    history_[history_next_] = line;
    history_next_ = (history_next_ + 1) % history_lines();
    heard_ = true;
    heights_old_ = true;
    if (++curve_lines_ >= lines_of_curve()) {
        curve_lines_ = 0;
        curve_next_ = true;
    }

    if (waterfall_height() == 0) {
        return;
    }
    // The peak, so that nothing short is lost. A long row is the mean, which the spectrum sums up
    const bool mean = look_.tuning.speed == Speed::Long;
    if (!mean) {
        for (size_t k = 0; k < spectrum_.bins(); ++k) {
            row_[k] = std::max(row_[k], shade[k]);
        }
    }
    // After a change of the speed the row that was begun may have more lines than one of the new speed takes
    if (++row_lines_ < lines_of_row()) {
        return;
    }
    if (mean) {
        spectrum_.take_mean(row_);
    }
    if (waiting_count_ == kWaiting) {  // Only when a copy hangs: the oldest goes
        waiting_first_ = (waiting_first_ + 1) % kWaiting;
        --waiting_count_;
    }
    const size_t next = (waiting_first_ + waiting_count_) % kWaiting;
    waiting_[next] = row_;
    waiting_as_[next] = mean                           ? Speed::Long
                        : row_lines_ > lines_per_row() ? Speed::Slow
                        : row_lines_ < lines_per_row() ? Speed::Rapid
                                                       : Speed::Fast;
    ++waiting_count_;
    row_.fill(0);
    row_lines_ = 0;
}

void View::add_row(const Spectrum::Line &line, int rise) {
    const size_t height = waterfall_height();
    const size_t width = place_.area.width;
    const Pair *below = lines_ > 0 ? pairs(newest_) : nullptr;  // None: black
    newest_ = (newest_ + height - 1) % height;
    Pair *row = pairs(newest_);
    for (size_t x = 0; x < width; ++x) {
        const uint16_t color = palette_[std::max(0, between(line, bin_[x], part_[x]) - rise)];
        row[x] = pair_of(color, below != nullptr ? static_cast<uint16_t>(below[x] >> 16) : kBlack);
    }
    mark_line(newest_, row);
    std::memcpy(row + to_second(), row, width * sizeof(Pair));
    lines_ = std::min(lines_ + 1, height);
    written_ += 2 * width * sizeof(Pair);
    changed(Pane::kWaterfall);
}

void View::write_rows() {
    if (waiting_count_ < rows_per_copy()) {
        return;
    }
    const size_t row_bytes = 2 * size_t(place_.area.width) * sizeof(Pair);  // Each line is there twice
    for (size_t i = 0; i < kRowsPerTick && waiting_count_ > 0 && written_ + row_bytes <= kWriteBytesPerTick; ++i) {
        add_row(waiting_[waiting_first_], rise_of(waiting_as_[waiting_first_]));
        waiting_first_ = (waiting_first_ + 1) % kWaiting;
        --waiting_count_;
    }
}

// On the right of the waveform
void View::add_column(uint32_t peak) {
    const int height = place_.curve_height;
    const int ring = ring_width();
    const size_t columns = ring / kWaveColumnWidth;
    const int bar = std::clamp<int>((peak * height + kWaveFullPeak / 2) / kWaveFullPeak, kWaveMinBar, height);
    const int top = (height - bar) / 2;
    uint16_t *row = wave_ring() + column_next_ * kWaveColumnWidth;
    for (int y = 0; y < height; ++y, row += ring) {
        std::fill_n(row, kWaveColumnWidth - 1, y >= top && y < top + bar ? kWaveColor : kBlack);
        row[kWaveColumnWidth - 1] = kBlack;
    }
    column_next_ = (column_next_ + 1) % columns;
    columns_ = std::min(columns_ + 1, columns);
    written_ += size_t{kWaveColumnWidth} * height * sizeof(uint16_t);
    changed(Pane::kCurve);
}

// As much of a picture as the tick may still write, and no more than it paints
void View::paint(uint16_t *picture, size_t pixels, size_t &painted, uint16_t color) {
    const size_t left = written_ < kWriteBytesPerTick ? kWriteBytesPerTick - written_ : 0;
    const size_t room = std::min(left, kPaintBytesPerTick) / sizeof(uint16_t);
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
    const int width = place_.area.width;
    // Only the bins in view, of which a pixel takes two. Mirrored, they run down
    const auto [first, last] = std::minmax(bin_[0], bin_[width - 1]);
    Spectrum::Line peak{};
    for (size_t k = first; k <= last + size_t{1}; ++k) {
        int most = 0;
        for (size_t i = 0; i < history_lines(); ++i) {
            most = std::max<int>(most, history_[i][k]);
        }
        peak[k] = static_cast<uint8_t>(most);
    }
    for (int x = 0; x < width; ++x) {
        peak_[x] = between(peak, bin_[x], part_[x]);
    }
    // The mean of the pixels around, whose sum moves along. At the ends there are fewer
    constexpr int kAround = 2 * kSmooth + 1;
    const int full = std::max(0, place_.curve_height - 3);  // Above the 2 px line and the baseline
    int sum = 0, count = 0;
    for (int x = -kSmooth; x < width; ++x) {
        if (x + kSmooth < width) {
            sum += peak_[x + kSmooth];
            ++count;
        }
        if (x > kSmooth) {
            sum -= peak_[x - kSmooth - 1];
            --count;
        }
        if (x >= 0) {
            const int mean = count == kAround ? sum / kAround : sum / count;
            height_[x] = static_cast<uint8_t>((mean * full + 127) / 255);
        }
    }
}

void View::update_tints() {
    const int width = place_.area.width;
    const auto paint = [&](int from, int end, Tint tint) {
        std::fill(tint_.begin() + from, tint_.begin() + std::max(from, end), tint);
    };
    if (columns_heard_.first < 0) {
        paint(0, width, Tint::kAll);
    } else {
        paint(0, width, Tint::kUnheard);
        paint(columns_heard_.first, columns_heard_.end, Tint::kHeard);
    }
    for (const int x : {marks_.filter_low, marks_.filter_high}) {
        if (x >= 0) {
            paint(x, x + 2, look_.transmit ? Tint::kTransmitFilter : Tint::kFilter);
        }
    }
    if (marks_.pitch >= 0) {
        paint(marks_.pitch, marks_.pitch + 2, Tint::kPitch);
    }
}

inline View::Column View::target(int x) const {
    const int height = place_.curve_height;
    if (!heard_ || height < 4) {
        return {static_cast<uint8_t>(height - 1), static_cast<uint8_t>(height - 1), tint_[x]};
    }
    // The line reaches to its left neighbor, so that it has no gaps where it is steep
    const int here = height - 3 - height_[x];
    const int left = x > 0 ? height - 3 - height_[x - 1] : here;
    return {static_cast<uint8_t>(std::min(here, left)), static_cast<uint8_t>(std::max(here, left) + 2), tint_[x]};
}

// Writes the pixels that differ from the column as it is, or all of it when that is not known
void View::draw_column(int x, const Column &next, bool all) {
    const Column old = drawn_[x];
    const int height = place_.curve_height;
    const int width = place_.area.width;
    const Shades &shades = kShades[static_cast<size_t>(next.tint)];
    uint16_t *const pixels = memory_.curve + x;
    int count = 0;
    const auto draw = [&](int from, int to, uint16_t color) {
        count += std::max(0, to - from);
        for (uint16_t *pixel = pixels + from * width; from < to; ++from, pixel += width) {
            *pixel = color;
        }
    };
    if (all || old.tint != next.tint) {
        const auto color = [height](const Column &column, const Shades &of, int y) {
            return y < column.top ? of.above : y < column.bottom ? of.line : y < height - 1 ? of.fill : of.rule;
        };
        for (int y = 0; y < height; ++y) {
            const uint16_t pixel = color(next, shades, y);
            if (all || pixel != color(old, kShades[static_cast<size_t>(old.tint)], y)) {
                draw(y, y + 1, pixel);
            }
        }
    } else if (next.tint < Tint::kPitch) {  // A mark has no line that could move
        draw(old.top, next.top, shades.above);
        draw(next.top, std::min(next.bottom, old.top), shades.line);
        draw(std::max(next.top, old.bottom), next.bottom, shades.line);
        draw(next.bottom, old.bottom, shades.fill);
    }
    written_ += count * sizeof(uint16_t);
    if (count > 0 && !wave_covers()) {
        changed(Pane::kCurve);
    }
    drawn_[x] = next;
}

// Half of the curve's work in a tick: the heights with the lines that complete a row, the pixels in the next, so that
// its copy does not start with that of the row. What must be seen at once does not wait
void View::curve_tick() {
    const bool at_once = curve_now_ || known_ < place_.area.width || stale_ > 0;
    if (at_once && heights_old_) {
        update_heights();
        heights_old_ = false;
    }
    if (at_once || curve_due_) {
        const bool whole = draw_curve();
        curve_now_ = curve_now_ && !whole;
        curve_due_ = !whole;
        curve_next_ = curve_next_ && !at_once;  // Drawn with the rest
    }
    if (curve_next_) {
        if (heights_old_) {
            update_heights();
            heights_old_ = false;
        }
        curve_next_ = false;
        curve_due_ = true;
    }
}

// As many columns as the tick may still write, going round
bool View::draw_curve() {
    const int width = place_.area.width;
    const size_t most = place_.curve_height * sizeof(uint16_t);  // Of one column
    for (; known_ < width && written_ + most <= kWriteBytesPerTick; ++known_) {
        draw_column(known_, target(known_), true);
    }
    int i = 0;
    for (; known_ == width && i < width && written_ + most <= kWriteBytesPerTick; ++i) {
        const Column next = target(cursor_);
        if (next != drawn_[cursor_]) {
            draw_column(cursor_, next, false);
        }
        cursor_ = cursor_ + 1 < width ? cursor_ + 1 : 0;
    }
    stale_ = std::max(0, stale_ - i);
    return i == width;
}

void View::update_overlay() {
    const Overlay wanted = {.height = place_.area.height,
                            .curve_height = place_.curve_height,
                            .width = place_.area.width,
                            .marks = marks_,
                            .filter_color = filter_color()};
    if (wanted == overlay_) {
        return;
    }
    Overlay recolored = overlay_;
    recolored.filter_color = wanted.filter_color;
    if (recolored != wanted) {
        draw_overlay(overlay_, true);
    }
    draw_overlay(wanted, false);
    overlay_ = wanted;
    lose_shown();
}

void View::finish(bool waterfall_copying) {
    if (!opened()) {
        return;
    }
    const bool background_ready = background_painted_ == kBackgroundPixels;
    if (!waterfall_copying) {  // Its copy may read the ring, and the background below the rows there are
        if (background_ready) {
            update_overlay();  // Before the rows, so that what it writes counts for them
        }
        // The lines first, so that the new rows have them
        set_filter_columns(marks_, filter_color());
        write_rows();
    }
    if (background_ready) {
        // Before the curve, which could take all of every tick
        paint(black(), black_pixels(), black_painted_, kBlack);
        // Under the waveform of what is sent the curve rests, and is drawn anew after it. In CW the sound stays that
        // of the radio, and the curve goes on under the waveform
        if (wave_covers() && look_.source == Source::Sent) {
            stale_ = place_.area.width;
        } else if (place_.curve_height > 0) {
            curve_tick();
        }
    }
    paint(memory_.background, kBackgroundPixels, background_painted_, kBlack);
}

Blit View::background_blit(int top, int height) const {
    const Area &area = place_.area;
    return {memory_.background, kMaxWidth, kMaxHeight, 0, top, area.width, height, area.left, area.top + top};
}

size_t View::blits(Pane pane, std::span<Blit, kMaxPaneBlits> out) const {
    const size_t whole = whole_blits(pane, out);
    const int end = place_.area.top + place_.area.height - std::clamp(look_.covered_rows, 0, place_.area.height);
    size_t count = 0;
    for (size_t i = 0; i < whole; ++i) {
        Blit blit = out[i];
        blit.height = std::min(blit.height, end - blit.to_y);
        if (blit.paired) {
            blit.height = blit.height / 2 * 2;
        }
        if (blit.height > 0) {
            out[count++] = blit;
        }
    }
    return count;
}

size_t View::whole_blits(Pane pane, std::span<Blit, kMaxPaneBlits> out) const {
    if (fresh_ || background_painted_ < kBackgroundPixels || overlay_.width == 0) {
        return 0;
    }
    const Area &area = place_.area;
    const int width = area.width;
    const int curve = place_.curve_height;
    if (pane == Pane::kCurve) {
        if (curve == 0) {
            return 0;
        }
        if (wave_covers()) {
            return wave_blits(out);
        }
        const bool ready = known_ == width && stale_ == 0;
        out[0] = ready ? Blit{memory_.curve, width, curve, 0, 0, width, curve, area.left, area.top}
                       : background_blit(0, curve);
        return 1;
    }
    size_t count = 0;
    const int lines = static_cast<int>(lines_ + 1) / 2 * 2;  // Below an odd last one is a black one
    if (lines > 0) {
        out[count++] = {.picture = memory_.ring, .stride = width, .rows = 4 * waterfall_height(),
                        .x = 0, .y = 2 * static_cast<int>(pair_line(newest_)), .width = width, .height = lines,
                        .to_x = area.left, .to_y = area.top + curve, .paired = true};
    }
    if (curve + lines < area.height) {
        out[count++] = background_blit(curve + lines, area.height - curve - lines);
    }
    return count;
}

size_t View::take(Pane pane, std::span<Blit, kMaxPaneBlits> out) {
    const size_t count = blits(pane, out);
    Shown &shown = shown_[static_cast<size_t>(pane)];
    if (count == 0 || (!shown.changed && count == shown.count &&
                       std::equal(out.begin(), out.begin() + count, shown.blits.begin()))) {
        return 0;
    }
    // The rows below a waterfall that still grows, of which the screen has the background
    const auto there = [&](const Blit &blit) {
        return blit.picture == memory_.background && !shown.lost &&
               std::any_of(shown.blits.begin(), shown.blits.begin() + shown.count, [&](const Blit &old) {
                   return old.picture == blit.picture && old.y <= blit.y && old.y + old.height >= blit.y + blit.height;
               });
    };
    size_t taken = 0;
    std::array<Blit, kMaxPaneBlits> all;
    std::copy_n(out.begin(), count, all.begin());
    for (size_t i = 0; i < count; ++i) {
        if (!there(all[i])) {
            out[taken++] = all[i];
        }
    }
    shown = {.blits = all, .count = count, .changed = false, .lost = false};
    return taken;
}

void View::lose_shown() {
    for (Shown &shown : shown_) {
        shown.changed = shown.lost = true;
    }
}

void View::show_anew() {
    curve_now_ = true;  // It may be a tick behind
    lose_shown();
}

// Black where there is no column yet, then the ring, in two parts where it wraps
size_t View::wave_blits(std::span<Blit> out) const {
    const Area &area = place_.area;
    const int height = place_.curve_height;
    const int ring = ring_width();
    const int valid = std::min(static_cast<int>(columns_) * kWaveColumnWidth, area.width);
    const int from = (static_cast<int>(column_next_) * kWaveColumnWidth + ring - valid) % ring;
    const int first = std::min(valid, ring - from);
    size_t count = 0;
    const auto part = [&](const uint16_t *picture, int stride, int x, int to_x, int width) {
        if (width > 0) {
            out[count++] = {picture, stride, height, x, 0, width, height, area.left + to_x, area.top};
        }
    };
    part(black(), area.width, 0, 0, area.width - valid);
    part(wave_ring(), ring, from, area.width - valid, first);
    part(wave_ring(), ring, 0, area.width - valid + first, valid - first);
    return count;
}

}  // namespace sound_scope
