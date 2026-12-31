// The pictures as the display would show them: the blits of View, put together on a screen. The buffers start out full
// of junk and lie between guards, and every tick is checked against the bound of what it may write. A second screen
// only gets what take() gives, as the display does, and must show the same.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <memory>
#include <numbers>
#include <numeric>
#include <random>
#include <string>
#include <vector>

#include "pc_fft.h"
#include "scope_view.h"
#include "unity.h"

using namespace sound_scope;

static_assert(rgb565(0x111317) == 0x10a3);  // Rounded as the theme does it, read from the board's screen

void setUp() {}
void tearDown() {}

namespace {

constexpr double kPi = std::numbers::pi;
constexpr size_t kTickSamples = 1584;  // 33 ms
constexpr size_t kFrameSamples = 864;  // 18 ms: a tick at the panel's rate
constexpr uint16_t kJunk = 0xdead;     // No color of a picture
constexpr uint16_t kUnder = 0x0821;    // What LVGL has on the screen: no color of a picture either
constexpr uint16_t kGap = 0x10a3;      // Between the parts of a picture that is written out
constexpr size_t kGuard = 4096;
constexpr int kScreenWidth = 1280, kScreenHeight = 720;
constexpr int kCurve = 62;
const Area kBelow = {.left = 24, .top = 424, .width = 1232, .height = 196};
const Place kSpectrum = {.area = kBelow, .curve_height = kCurve};
const Place kTall = {.area = {.left = 24, .top = 258, .width = 1232, .height = 290}, .curve_height = 88};
// The large area of the 1280x720 board with the F-key labels off, and with them after a press
const Place kLarge = {.area = {.left = 24, .top = 258, .width = 1232, .height = 389}, .curve_height = 88};
const Place kMiddle = {.area = {.left = 24, .top = 258, .width = 1232, .height = 332}, .curve_height = 88};
constexpr int kLargeRows = 300;  // Of the waterfall in kLarge: the last row of that stays black
Place place_of(int width, int height, int curve) {
    return {.area = {.left = 24, .top = 424, .width = width, .height = height}, .curve_height = curve};
}

struct Buffer {
    std::vector<uint16_t> all;
    size_t size;

    explicit Buffer(size_t pixels) : all(pixels + 2 * kGuard, kJunk), size(pixels) {}
    uint16_t *data() { return all.data() + kGuard; }
    bool guards_whole() const {
        const auto junk = [](uint16_t pixel) { return pixel == kJunk; };
        return std::all_of(all.begin(), all.begin() + kGuard, junk) && std::all_of(all.end() - kGuard, all.end(), junk);
    }
};

// A row of a copy, as it comes to the screen
std::vector<uint16_t> row_of(const Blit &b, int y) {
    std::vector<uint16_t> row(b.width);
    if (b.paired) {
        // By the byte, as the copy takes it: the row below comes first
        const uint16_t *from = b.picture + 2 * (static_cast<size_t>((b.y + y) / 2) * b.stride + b.x);
        for (int x = 0; x < b.width; ++x) {
            row[x] = from[2 * x + ((b.y + y) % 2 == 0)];
        }
    } else {
        std::copy_n(b.picture + static_cast<size_t>(b.y + y) * b.stride + b.x, b.width, row.begin());
    }
    return row;
}

struct Rig {
    Buffer background{View::kBackgroundPixels};
    Buffer curve{View::kCurvePixels};
    Buffer ring{View::kRingPixels};
    alignas(16) std::array<int16_t, kFinePoints> fft{};
    std::unique_ptr<View> view = std::make_unique<View>();
    Place place{};
    std::vector<uint16_t> screen = std::vector<uint16_t>(size_t{kScreenWidth} * kScreenHeight, kUnder);
    std::vector<uint16_t> shown = screen;  // Only what take() gave
    std::array<std::vector<Blit>, kPanes> taken;  // The last time
    size_t most_written = 0;
    size_t most_blits = 0;
    bool check_writes = true;
    int covered = 0;  // Rows of the area, as the last look had it

    Rig() { view->init({background.data(), curve.data(), ring.data(), fft.data()}, transform, nullptr); }

    std::array<Buffer *, 3> buffers() { return {&background, &curve, &ring}; }

    void open(const Place &with) {
        place = with;
        covered = 0;
        TEST_ASSERT_TRUE(view->open(place));
        std::fill(screen.begin(), screen.end(), kUnder);
        std::fill(shown.begin(), shown.end(), kUnder);
    }

    void tick(const Look &look, std::span<const int16_t> sound = {}, bool waterfall_copying = false) {
        std::array<std::vector<uint16_t>, 3> before;
        if (check_writes) {
            for (size_t b = 0; b < before.size(); ++b) {
                before[b] = buffers()[b]->all;
            }
        }
        covered = std::clamp(look.covered_rows, 0, place.area.height);
        view->begin(look);
        for (size_t at = 0; at < sound.size(); at += 512) {
            view->feed(sound.subspan(at, std::min<size_t>(512, sound.size() - at)));
        }
        view->finish(waterfall_copying);
        TEST_ASSERT_LESS_OR_EQUAL(View::kWriteBytesPerTick, view->written());
        most_written = std::max(most_written, view->written());
        if (check_writes) {
            size_t changed = 0;
            for (size_t b = 0; b < before.size(); ++b) {
                const std::vector<uint16_t> &after = buffers()[b]->all;
                // Alike blocks are passed over: the buffers are large, and the tests have no optimizer
                for (size_t at = 0; at < before[b].size(); at += 256) {
                    const size_t end = std::min(before[b].size(), at + 256);
                    if (std::memcmp(&before[b][at], &after[at], (end - at) * sizeof(uint16_t)) == 0) {
                        continue;
                    }
                    for (size_t i = at; i < end; ++i) {
                        changed += before[b][i] != after[i];
                    }
                }
            }
            TEST_ASSERT_LESS_OR_EQUAL(view->written(), changed * sizeof(uint16_t));
        }
        for (const Buffer *buffer : buffers()) {
            TEST_ASSERT_TRUE(buffer->guards_whole());
        }
        compose();
        copy(waterfall_copying);
    }

    // LVGL draws over the lowest rows of the area
    void draw_over(int rows) {
        const Area &area = place.area;
        for (int y = area.top + area.height - rows; y < area.top + area.height; ++y) {
            std::fill_n(screen.begin() + static_cast<size_t>(y) * kScreenWidth + area.left, area.width, kUnder);
            std::fill_n(shown.begin() + static_cast<size_t>(y) * kScreenWidth + area.left, area.width, kUnder);
        }
    }

    // All that makes up the picture
    std::vector<Blit> blits() const {
        std::vector<Blit> all;
        for (const Pane pane : {Pane::kCurve, Pane::kWaterfall}) {
            std::array<Blit, View::kMaxPaneBlits> part;
            const size_t count = view->blits(pane, part);
            all.insert(all.end(), part.begin(), part.begin() + count);
        }
        return all;
    }

    // As the display does: what take() gives, and of the waterfall only while none of its copies is under way
    void copy(bool waterfall_copying) {
        for (const Pane pane : {Pane::kCurve, Pane::kWaterfall}) {
            if (pane == Pane::kWaterfall && waterfall_copying) {
                continue;
            }
            std::array<Blit, View::kMaxPaneBlits> part;
            const size_t count = view->take(pane, part);
            auto &last = taken[static_cast<size_t>(pane)];
            last.assign(part.begin(), part.begin() + count);
            for (const Blit &b : last) {
                for (int y = 0; y < b.height; ++y) {
                    const std::vector<uint16_t> row = row_of(b, y);
                    std::copy(row.begin(), row.end(),
                              shown.begin() + static_cast<size_t>(b.to_y + y) * kScreenWidth + b.to_x);
                }
            }
        }
        if (!waterfall_copying) {
            TEST_ASSERT_TRUE_MESSAGE(shown == screen, "take() left something old on the screen");
        }
    }

    // As the copies would, checking that they stay inside the area and cover what is in sight once, or nothing
    void compose() {
        const std::vector<Blit> all = blits();
        most_blits = std::max(most_blits, all.size());
        std::vector<uint8_t> copies(screen.size(), 0);
        for (size_t i = 0; i < all.size(); ++i) {
            const Blit &b = all[i];
            const Buffer *source = nullptr;
            for (const Buffer *buffer : buffers()) {
                const uint16_t *start = buffer->all.data() + kGuard;
                if (b.picture >= start && b.picture < start + buffer->size) {
                    source = buffer;
                }
            }
            TEST_ASSERT_NOT_NULL(source);
            const size_t offset = b.picture - (source->all.data() + kGuard);
            TEST_ASSERT_LESS_OR_EQUAL(source->size - offset, static_cast<size_t>(b.stride) * b.rows);
            if (b.paired) {
                TEST_ASSERT_EQUAL(0, (b.rows | b.y | b.height | b.to_y) % 2);
            }
            TEST_ASSERT_TRUE(b.width > 0 && b.height > 0 && b.x >= 0 && b.y >= 0 && b.x + b.width <= b.stride &&
                             b.y + b.height <= b.rows);
            const auto inside = [&b](const Area &area) {
                return b.to_x >= area.left && b.to_y >= area.top && b.to_x + b.width <= area.left + area.width &&
                       b.to_y + b.height <= area.top + area.height;
            };
            TEST_ASSERT_TRUE(inside(place.area));
            for (int y = 0; y < b.height; ++y) {  // By the row, which is fast also without an optimizer
                const size_t to = static_cast<size_t>(b.to_y + y) * kScreenWidth + b.to_x;
                const std::vector<uint16_t> row = row_of(b, y);
                TEST_ASSERT_TRUE(std::count(row.begin(), row.end(), kJunk) == 0);
                std::copy(row.begin(), row.end(), screen.begin() + to);
                for (int x = 0; x < b.width; ++x) {
                    ++copies[to + x];
                }
            }
        }
        const Area &area = place.area;
        const uint8_t first = copies[static_cast<size_t>(area.top) * kScreenWidth + area.left];
        TEST_ASSERT_LESS_OR_EQUAL(1, first);
        for (int y = area.top; y < area.top + area.height; ++y) {
            const uint8_t wanted = y < area.top + area.height - covered ? first : 0;
            const auto row = copies.begin() + static_cast<size_t>(y) * kScreenWidth + area.left;
            TEST_ASSERT_EQUAL(area.width, std::count(row, row + area.width, wanted));
        }
    }

    // Long enough without sound for everything that was spread over ticks
    void settle(const Look &look) {
        for (int i = 0; i < 90; ++i) {
            tick(look);
        }
    }

    // In the area of the picture
    uint16_t at(int x, int y) const { return on_screen(place.area, x, y); }
    uint16_t on_screen(const Area &area, int x, int y) const {
        return screen[static_cast<size_t>(area.top + y) * kScreenWidth + area.left + x];
    }
    std::vector<uint16_t> pixels(const Area &area) const {
        std::vector<uint16_t> out;
        for (int y = 0; y < area.height; ++y) {
            for (int x = 0; x < area.width; ++x) {
                out.push_back(on_screen(area, x, y));
            }
        }
        return out;
    }
};

// Sines and noise, running on from one call to the next
struct Sound {
    struct Tone {
        double hz, amplitude;
    };
    std::vector<Tone> tones{};
    double noise = 30;
    size_t sample = 0;
    std::mt19937 random{1};

    std::vector<int16_t> take(size_t count) {
        std::normal_distribution<double> hiss(0, 1);
        std::vector<int16_t> out(count);
        for (int16_t &value : out) {
            double sum = noise * hiss(random);
            for (const Tone &tone : tones) {
                sum += tone.amplitude * std::sin(2 * kPi * tone.hz * sample / kInputHz);
            }
            ++sample;
            value = static_cast<int16_t>(std::clamp(sum, -32767.0, 32767.0));
        }
        return out;
    }
};

void play(Rig &rig, const Look &look, Sound &sound, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        rig.tick(look, sound.take(kTickSamples));
    }
}

double column_of(const Area &area, const Look &look, double hz) {
    return (hz - look.low_hz) * (area.width - 1) / (look.high_hz - look.low_hz);
}

int brightness(uint16_t pixel) {
    return (pixel >> 11) * 2 + ((pixel >> 5) & 63) + (pixel & 31) * 2;
}

// The middle of the columns that are as large as the largest
template <typename Value>
double peak_column(int width, Value value) {
    int largest = 0;
    for (int x = 0; x < width; ++x) {
        largest = std::max(largest, value(x));
    }
    double sum = 0;
    int count = 0;
    for (int x = 0; x < width; ++x) {
        if (value(x) >= largest) {
            sum += x;
            ++count;
        }
    }
    return sum / count;
}

// Rows from the baseline up to the line of the curve
int curve_height_at(const Rig &rig, int x) {
    const int curve = rig.place.curve_height;
    for (int y = 0; y < curve - 1; ++y) {
        if (rig.at(x, y) == kCurveColor) {
            return curve - 1 - y;
        }
    }
    return 0;
}

void a_sine_appears_at_its_column_on_each_scale() {
    struct Case {
        int low, high;
        double hz;
    };
    const Case cases[] = {{400, 1000, 450},  {400, 1000, 700},  {400, 1000, 960},  {100, 2900, 300},
                          {100, 2900, 1500}, {100, 2900, 2800}, {0, 5000, 200},    {0, 5000, 2500},
                          {0, 5000, 4800},   {0, 5000, 4950}};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    for (const Case &c : cases) {
        const Look look = {.low_hz = c.low, .high_hz = c.high};
        Sound sound{.tones = {{c.hz, 1000}}};
        rig->open(kSpectrum);
        rig->settle(look);
        play(*rig, look, sound, 30);
        // Hann: a sine between two bins is as high in both, so within a bin
        const double tolerance = 1.0 * kRateHz / kFftPoints * (kBelow.width - 1) / (c.high - c.low) + 2;
        const double want = column_of(kBelow, look, c.hz);
        const double waterfall = peak_column(kBelow.width, [&](int x) { return brightness(rig->at(x, 62)); });
        const double curve = peak_column(kBelow.width, [&](int x) { return curve_height_at(*rig, x); });
        char message[80];
        std::snprintf(message, sizeof(message), "%d to %d, %.0f Hz", c.low, c.high, c.hz);
        TEST_ASSERT_DOUBLE_WITHIN_MESSAGE(tolerance, want, waterfall, message);
        TEST_ASSERT_DOUBLE_WITHIN_MESSAGE(tolerance, want, curve, message);
    }
}

// What is loud in the waterfall stands high in the curve, and what is black there is low
void curve_and_waterfall_agree() {
    const Look look = {.low_hz = 0, .high_hz = 3600};
    Sound sound{.tones = {{500, 4000}, {1400, 1500}, {2600, 500}}, .noise = 10};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->settle(look);
    play(*rig, look, sound, 40);
    for (const Sound::Tone &tone : sound.tones) {
        const int x = static_cast<int>(std::lround(column_of(kBelow, look, tone.hz)));
        TEST_ASSERT_GREATER_THAN(40, curve_height_at(*rig, x));
        TEST_ASSERT_GREATER_THAN(100, brightness(rig->at(x, 62)));
    }
    for (const int hz : {200, 1000, 2000, 3300}) {
        const int x = static_cast<int>(std::lround(column_of(kBelow, look, hz)));
        TEST_ASSERT_LESS_THAN(15, curve_height_at(*rig, x));
        TEST_ASSERT_LESS_THAN(40, brightness(rig->at(x, 62)));
    }
}

void check_lines(const Rig &rig, const Look &look) {
    const Area &area = rig.place.area;
    const auto first = [&](int hz) {
        if (hz < look.low_hz || hz > look.high_hz) {
            return -10;
        }
        return std::clamp(static_cast<int>(std::lround(column_of(area, look, hz))) - 1, 0, area.width - 2);
    };
    const int low = first(look.line_low_hz);
    const int high = first(look.line_high_hz);
    const int pitch = first(look.pitch_hz);
    const auto on = [](int line, int x) { return x == line || x == line + 1; };
    const uint16_t filter = look.transmit ? kTransmitFilterColor : kFilterColor;
    for (int y = 0; y < area.height; ++y) {
        for (int x = 0; x < area.width; ++x) {
            const bool in_curve = y < rig.place.curve_height;
            const uint16_t pixel = rig.at(x, y);
            if (in_curve && on(pitch, x)) {
                TEST_ASSERT_EQUAL_HEX16(kPitchColor, pixel);
            } else if (on(low, x) || on(high, x)) {
                TEST_ASSERT_EQUAL_HEX16(filter, pixel);
            } else {
                TEST_ASSERT_TRUE(pixel != kFilterColor && pixel != kTransmitFilterColor && pixel != kPitchColor);
            }
        }
    }
}

void filter_and_pitch_lines_are_where_they_belong() {
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    Sound sound{.tones = {{700, 2000}}, .noise = 300};
    for (Look look : {Look{.low_hz = 100, .high_hz = 2900, .line_low_hz = 300, .line_high_hz = 2700},
                      Look{.low_hz = 400, .high_hz = 1000, .line_low_hz = 450, .line_high_hz = 950, .pitch_hz = 700},
                      Look{.low_hz = 0, .high_hz = 5000, .line_low_hz = 0, .line_high_hz = 5000},
                      Look{.low_hz = 0, .high_hz = 3600, .line_low_hz = 200, .line_high_hz = 4000, .pitch_hz = 200}}) {
        rig->open(kSpectrum);
        rig->settle(look);
        check_lines(*rig, look);  // Without any sound
        play(*rig, look, sound, 8);
        check_lines(*rig, look);
        // Moved and taken away while the waterfall holds lines
        look.line_low_hz += 30;
        look.line_high_hz -= 100;
        look.pitch_hz = -1;
        play(*rig, look, sound, 8);
        rig->settle(look);
        check_lines(*rig, look);
        // Gray while transmitting, in every row of the waterfall at once, and back
        for (const bool transmit : {true, false}) {
            look.transmit = transmit;
            play(*rig, look, sound, 1);
            const uint16_t gray_or_not = transmit ? kTransmitFilterColor : kFilterColor;
            const int x = static_cast<int>(std::lround(column_of(kBelow, look, look.line_low_hz)));
            for (int y = kCurve; y < kBelow.height; ++y) {
                const bool drawn = rig->at(std::max(x - 1, 0), y) == gray_or_not || rig->at(x, y) == gray_or_not;
                TEST_ASSERT_TRUE(drawn);
            }
            rig->settle(look);
            check_lines(*rig, look);
        }
        look.line_low_hz = look.line_high_hz = -1;
        rig->settle(look);
        check_lines(*rig, look);
    }
}

// The lines of a filter being changed come, move and go over a picture that is otherwise as it would be without them:
// nothing is restarted or emptied, the noise is not learned again, and nothing stays where a line was
void the_lines_of_a_changing_filter_leave_nothing_behind() {
    for (const bool transmit : {false, true}) {
        const Look plain = {.transmit = transmit,
                            .low_hz = 200,
                            .high_hz = 2800,
                            .passband_low_hz = 200,
                            .passband_high_hz = 2800,
                            .tuning = {.averaging = 2, .flatten = true}};
        Look turned = plain;
        auto rig = std::make_unique<Rig>();
        auto without = std::make_unique<Rig>();
        rig->check_writes = without->check_writes = false;
        Sound sound{.tones = {{700, 2000}}, .noise = 600};
        Sound same = sound;
        const auto both = [&](int ticks) {
            for (int i = 0; i < ticks; ++i) {
                play(*rig, turned, sound, 1);
                play(*without, plain, same, 1);
            }
        };
        rig->open(kSpectrum);
        without->open(kSpectrum);
        both(200);
        TEST_ASSERT_TRUE(rig->screen == without->screen);
        // Comes, moves at every tick, and one of the two goes outside the scale
        for (int i = 0; i < 20; ++i) {
            turned.line_low_hz = 300 + 40 * i;
            turned.line_high_hz = i < 10 ? 2500 - 30 * i : 3000;
            both(1);
            check_lines(*rig, turned);
        }
        // Gone: at once, in the curve, in every row of the waterfall and in the rows that move down later
        turned.line_low_hz = turned.line_high_hz = -1;
        both(1);
        check_lines(*rig, turned);
        both(5);  // The curve of one rig may still be a tick older than the other's
        for (int i = 0; i < 100; ++i) {
            both(1);
            TEST_ASSERT_TRUE(rig->screen == without->screen);
        }
        // And without sound, where only the background shows
        rig->open(kSpectrum);
        without->open(kSpectrum);
        rig->settle(plain);
        without->settle(plain);
        turned.line_low_hz = 900;
        rig->tick(turned);
        without->tick(plain);
        TEST_ASSERT_FALSE(rig->screen == without->screen);
        turned.line_low_hz = -1;
        rig->tick(turned);
        without->tick(plain);
        TEST_ASSERT_TRUE(rig->screen == without->screen);
    }
}

void nothing_but_the_baseline_and_lines_without_sound() {
    const Look look = {.low_hz = 100, .high_hz = 2900, .line_low_hz = 300, .line_high_hz = 2700};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->settle(look);
    for (int y = 0; y < kBelow.height; ++y) {
        TEST_ASSERT_EQUAL_HEX16(y == kCurve - 1 ? kRuleColor : kBlack, rig->at(10, y));
    }
}

// Another scale: none of the old lines stays, and a tick writes no more than it may, also after a pause
void another_scale_starts_an_empty_waterfall() {
    Look look = {.low_hz = 0, .high_hz = 3600};
    Sound sound{.tones = {{800, 8000}}, .noise = 2000};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->settle(look);
    play(*rig, look, sound, 150);
    look = {.low_hz = 400, .high_hz = 1000, .line_low_hz = 500, .line_high_hz = 900, .pitch_hz = 700};
    rig->tick(look, sound.take(View::kMaxSamplesPerTick));
    int lit = 0;
    for (int y = kCurve + 3; y < kBelow.height; ++y) {
        lit += rig->at(100, y) != kBlack;
    }
    TEST_ASSERT_EQUAL(0, lit);
    for (int i = 0; i < 20; ++i) {
        rig->tick(look, sound.take(View::kMaxSamplesPerTick));
    }
    TEST_ASSERT_LESS_OR_EQUAL(View::kWriteBytesPerTick, rig->most_written);
    TEST_ASSERT_EQUAL(3, rig->most_blits);
}

// The pixels of a row of the waterfall, the filter's lines aside: how many are lit or bright, and how bright they are
struct Row {
    int lit = 0, bright = 0;
    double mean = 0;
};

Row row_of(const Rig &rig, int y) {
    Row row;
    const int width = rig.place.area.width;
    for (int x = 0; x < width; ++x) {
        const uint16_t pixel = rig.at(x, y);
        if (pixel == kFilterColor || pixel == kTransmitFilterColor) {
            continue;
        }
        row.lit += pixel != kBlack;
        row.bright += brightness(pixel) > 100;
        row.mean += static_cast<double>(brightness(pixel)) / width;
    }
    return row;
}

// Of a waterfall without the filter's lines, to compare rows that moved down
std::vector<uint16_t> row_pixels(const Rig &rig, int y) {
    std::vector<uint16_t> out;
    for (int x = 0; x < rig.place.area.width; ++x) {
        const uint16_t pixel = rig.at(x, y);
        out.push_back(pixel == kFilterColor || pixel == kTransmitFilterColor ? kBlack : pixel);
    }
    return out;
}

int red(uint16_t pixel) { return pixel >> 11; }
int green(uint16_t pixel) { return (pixel >> 5) & 63; }
int blue(uint16_t pixel) { return pixel & 31; }

// Same sound, both sets of colors: the curve is the same to the pixel. In the waterfall the noise, black or nearly in
// BLUE, is a dark blue, and a strong signal ends in orange-red
void the_classic_colors_show_the_noise_dark_blue_and_leave_the_curve() {
    Look look = {.low_hz = 0, .high_hz = 3600};
    Sound sound{.tones = {{1800, 12000}}, .noise = 300};
    Sound same = sound;
    auto plain = std::make_unique<Rig>();
    auto classic = std::make_unique<Rig>();
    plain->open(kSpectrum);
    classic->open(kSpectrum);
    Look other = look;
    other.tuning.colors = Colors::Classic;
    for (int i = 0; i < 90; ++i) {
        plain->tick(look, sound.take(kTickSamples));
        classic->tick(other, same.take(kTickSamples));
    }
    const Area curve = {.left = kBelow.left, .top = kBelow.top, .width = kBelow.width, .height = kCurve};
    TEST_ASSERT_TRUE(plain->pixels(curve) == classic->pixels(curve));
    const int strong = static_cast<int>(std::lround(column_of(kBelow, look, 1800)));
    int black = 0, dark_blue = 0, all = 0;
    for (int y = kCurve + 4; y < kCurve + 60; ++y) {
        for (int x = kBelow.width * 2 / 3; x < kBelow.width; ++x) {  // Noise only
            const uint16_t pixel = classic->at(x, y);
            black += brightness(plain->at(x, y)) < 16;
            dark_blue += blue(pixel) >= 4 && blue(pixel) <= 16 && blue(pixel) > 2 * red(pixel) && green(pixel) < 16;
            ++all;
        }
        TEST_ASSERT_TRUE(red(classic->at(strong, y)) == 31 && green(classic->at(strong, y)) < 24);
        TEST_ASSERT_EQUAL(0, blue(classic->at(strong, y)) / 4);
    }
    TEST_ASSERT_GREATER_THAN(all * 3 / 4, black);
    TEST_ASSERT_GREATER_THAN(all * 3 / 4, dark_blue);
}

void a_change_of_colors_starts_an_empty_waterfall() {
    Look look = {.low_hz = 0, .high_hz = 3600};
    Sound sound{.tones = {{800, 8000}}, .noise = 200};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->settle(look);
    play(*rig, look, sound, 150);
    const int tone = static_cast<int>(std::lround(column_of(kBelow, look, 800)));
    const auto lit = [&rig, tone] {
        int count = 0;
        for (int y = kCurve + 3; y < kBelow.height; ++y) {
            count += rig->at(tone, y) != kBlack;
        }
        return count;
    };
    for (const Colors colors : {Colors::Classic, Colors::Blue}) {
        TEST_ASSERT_GREATER_THAN(40, lit());
        look.tuning.colors = colors;
        rig->tick(look, sound.take(View::kMaxSamplesPerTick));
        TEST_ASSERT_LESS_OR_EQUAL(1, lit());  // A row may have come with this tick
        play(*rig, look, sound, 60);
    }
    TEST_ASSERT_LESS_OR_EQUAL(View::kWriteBytesPerTick, rig->most_written);
}

// Receive, transmit, receive: one waterfall in one set of colors, only the filter's lines turn gray
void transmit_goes_on_in_the_same_waterfall_and_colors() {
    Look receive = {.line_low_hz = 300, .line_high_hz = 2700};
    Look transmit = receive;
    transmit.source = Source::Sent;
    transmit.transmit = true;
    Sound radio{.tones = {{900, 6000}}, .noise = 300};
    Sound microphone{.tones = {{1700, 6000}}, .noise = 100};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->settle(receive);
    play(*rig, receive, radio, 30);
    const std::vector<uint16_t> last_received = row_pixels(*rig, kCurve);

    // The first tick of the change-over: the old line is still at the top, or moved down by the new one
    rig->tick(transmit, microphone.take(kTickSamples));
    int moved = 0;
    while (moved < 3 && row_pixels(*rig, kCurve + moved) != last_received) {
        ++moved;
    }
    TEST_ASSERT_LESS_THAN(3, moved);
    play(*rig, transmit, microphone, 29);
    const int sent_tone = static_cast<int>(std::lround(column_of(kBelow, transmit, 1700)));
    const int received_tone = static_cast<int>(std::lround(column_of(kBelow, receive, 900)));
    TEST_ASSERT_GREATER_THAN(100, brightness(rig->at(sent_tone, kCurve)));
    TEST_ASSERT_GREATER_THAN(100, brightness(rig->at(received_tone, kCurve + 40)));  // What was received before it
    const auto count = [&](uint16_t color) {
        int n = 0;
        for (int y = 0; y < kCurve; ++y) {
            for (int x = 0; x < kBelow.width; ++x) {
                n += rig->at(x, y) == color;
            }
        }
        return n;
    };
    TEST_ASSERT_GREATER_THAN(100, count(kFillColor));
    TEST_ASSERT_GREATER_THAN(1000, count(kCurveColor));
    TEST_ASSERT_GREATER_THAN(1000, count(kRuleColor));
    check_lines(*rig, transmit);  // Gray

    play(*rig, receive, radio, 30);
    TEST_ASSERT_GREATER_THAN(100, brightness(rig->at(received_tone, kCurve)));
    TEST_ASSERT_GREATER_THAN(100, brightness(rig->at(sent_tone, kCurve + 40)));
    check_lines(*rig, receive);
}

// No line holds both sounds
void a_change_of_source_starts_the_window_afresh() {
    const Look radio_look = {};
    Look sent_look = {.source = Source::Sent, .transmit = true};
    Sound radio{.tones = {{500, 8000}}, .noise = 30};
    Sound microphone{.tones = {{2500, 8000}}, .noise = 30};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->settle(radio_look);
    play(*rig, radio_look, radio, 30);
    const int old_tone = static_cast<int>(std::lround(column_of(kBelow, radio_look, 500)));
    TEST_ASSERT_GREATER_THAN(100, brightness(rig->at(old_tone, kCurve)));
    // Four ticks make three lines: nothing where the radio's tone was, in them or in the curve
    play(*rig, sent_look, microphone, 4);
    for (int y = kCurve; y < kCurve + 3; ++y) {
        TEST_ASSERT_LESS_THAN(20, brightness(rig->at(old_tone, y)));
    }
    TEST_ASSERT_GREATER_THAN(100, brightness(rig->at(old_tone, kCurve + 3)));
    TEST_ASSERT_LESS_THAN(15, curve_height_at(*rig, old_tone));
}

// The microphone is digital silence until PTT opens it. That must not be taken for the noise of the room
void the_room_after_digital_silence_is_not_painted_white() {
    const Look receive = {};
    const Look transmit = {.source = Source::Sent, .transmit = true};
    Sound radio{.noise = 2000};
    Sound room{.noise = 200};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->settle(receive);
    play(*rig, receive, radio, 30);
    for (int i = 0; i < 30; ++i) {
        rig->tick(transmit, std::vector<int16_t>(kTickSamples, 0));
    }
    for (int y = kCurve; y < kCurve + 25; ++y) {
        TEST_ASSERT_EQUAL(0, row_of(*rig, y).lit);  // Digital silence stays black
    }
    // PTT opens in the middle of a line
    std::vector<int16_t> opening = room.take(kTickSamples);
    std::fill_n(opening.begin(), 700, 0);
    rig->tick(transmit, opening);
    for (int i = 0; i < 30; ++i) {
        rig->tick(transmit, room.take(kTickSamples));
        const Row newest = row_of(*rig, kCurve);
        TEST_ASSERT_LESS_THAN(12.0, newest.mean);
        TEST_ASSERT_LESS_THAN(kBelow.width / 100, newest.bright);
    }
    // And a voice in that room stands out
    Sound voice{.tones = {{800, 4000}}, .noise = 200};
    play(*rig, transmit, voice, 6);
    TEST_ASSERT_GREATER_THAN(100, brightness(rig->at(static_cast<int>(column_of(kBelow, transmit, 800)), kCurve)));
}

// Loud hiss from the radio, a quiet room at the microphone: neither is painted with the other's floor
void each_source_keeps_its_own_noise_floor() {
    const Look receive = {};
    const Look transmit = {.source = Source::Sent, .transmit = true};
    Sound radio{.noise = 3000};
    Sound room{.noise = 30};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->settle(receive);
    play(*rig, receive, radio, 60);
    play(*rig, transmit, room, 60);
    for (int round = 0; round < 3; ++round) {
        for (int i = 0; i < 8; ++i) {
            rig->tick(receive, radio.take(kTickSamples));
            TEST_ASSERT_LESS_THAN(12.0, row_of(*rig, kCurve).mean);
        }
        for (int i = 0; i < 8; ++i) {
            rig->tick(transmit, room.take(kTickSamples));
            TEST_ASSERT_LESS_THAN(12.0, row_of(*rig, kCurve).mean);
        }
    }
    // The radio's hiss is in the room now: far over its floor, and bright at once
    rig->tick(transmit, radio.take(kTickSamples));
    rig->tick(transmit, radio.take(kTickSamples));
    TEST_ASSERT_GREATER_THAN(60.0, row_of(*rig, kCurve).mean);
}

// Every tick of change-overs with all at once, the largest place and the most sound a tick takes: transmit and source,
// the filter, and the wave coming and going, also while the pictures are first painted
void a_change_over_stays_within_the_write_bound() {
    for (const Place &place : {place_of(1232, 196, 0), place_of(1232, 196, 42), kSpectrum, kTall,
                               Place{.area = kTall.area, .curve_height = 0}}) {
        Sound sound{.tones = {{700, 12000}, {2100, 6000}}, .noise = 1500};
        auto rig = std::make_unique<Rig>();
        rig->open(place);
        Look look = {.line_low_hz = 300, .line_high_hz = 2700, .pitch_hz = 700};
        for (int i = 0; i < 90; ++i) {
            look.wave = i < 30 || i % 2 == 0;
            look.transmit = i % 4 < 2;
            look.source = i % 8 < 4 ? Source::Sent : Source::Radio;
            if (i % 3 == 0) {
                look.line_low_hz += 20;
                look.line_high_hz -= 20;
            }
            rig->tick(look, sound.take(View::kMaxSamplesPerTick));
        }
        TEST_ASSERT_LESS_OR_EQUAL(View::kWriteBytesPerTick, rig->most_written);
    }
}

// The tallest picture is more than a tick may write, so it comes over several: the waterfall and a flat curve at
// once, then the waveform's black, then the curve itself
void the_tall_picture_is_complete_after_some_ticks() {
    const Look look = {.line_low_hz = 300, .line_high_hz = 2700};
    Sound sound{.tones = {{900, 8000}}, .noise = 1500};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->settle(look);  // The background is painted once, after the first open ever
    rig->open(kTall);
    const auto live = [&] {
        const std::vector<Blit> blits = rig->blits();
        return std::any_of(blits.begin(), blits.end(), [&](const Blit &b) {
            const uint16_t *curve = rig->curve.data();
            return b.picture == curve;
        });
    };
    int ticks = 0;
    for (; ticks < 100 && !live(); ++ticks) {
        rig->tick(look, sound.take(kTickSamples));
    }
    TEST_ASSERT_LESS_OR_EQUAL(22, ticks);
    TEST_ASSERT_LESS_OR_EQUAL(View::kWriteBytesPerTick, rig->most_written);
}

// Random looks and places, then the same pixels as pictures that had only what they still hold
void equal_to_a_complete_redraw() {
    std::mt19937 random(7);
    const auto any = [&](int from, int to) { return std::uniform_int_distribution<int>(from, to)(random); };
    const Place places[] = {
        kSpectrum,
        kTall,
        {.area = {.left = 0, .top = 0, .width = 1232, .height = 290}, .curve_height = 0},
        {.area = {.left = 10, .top = 200, .width = 801, .height = 150}, .curve_height = View::kMaxCurveHeight},
        place_of(1001, 116, 42),
        kLarge};
    const std::array<std::array<int, 2>, 3> scales = {{{0, 3600}, {400, 1000}, {0, 5000}}};
    auto changed = std::make_unique<Rig>();
    changed->check_writes = false;
    for (int round = 0; round < 12; ++round) {
        const Place &with = places[round < 6 ? round : any(0, 5)];
        changed->open(with);
        Sound sound{.tones = {{600, 3000}, {1900, 1000}}, .noise = 200};
        Look look = {};
        using Ticks = std::vector<std::pair<Look, std::vector<int16_t>>>;
        Ticks spectrum, wave;  // What the spectrum and the waveform still hold
        for (int step = 0; step < 40; ++step) {
            const Look old = look;
            const int what = any(0, 13);
            if (what == 0) {
                const auto &scale = scales[any(0, 2)];
                look.low_hz = scale[0];
                look.high_hz = scale[1];
            } else if (what == 1) {
                look.wave = !look.wave;
            } else if (what == 2 || what == 3) {
                look.transmit = any(0, 1);
                look.source = static_cast<Source>(any(0, 1));
            } else if (what < 8) {
                look.line_low_hz = any(0, 1) ? any(0, 2000) : -1;
                look.line_high_hz = any(0, 1) ? look.line_low_hz + any(0, 1) * any(0, 2000) : -1;
                look.pitch_hz = any(0, 1) ? any(300, 1200) : -1;
            } else if (what >= 12) {
                look.heard_low_hz = any(0, 3) ? any(50, 2500) : -1;
                look.heard_high_hz = look.heard_low_hz + any(50, 2500);
            }
            if (look.low_hz != old.low_hz || look.high_hz != old.high_hz) {
                spectrum.clear();
            }
            if (look.wave && !old.wave) {
                wave.clear();
            }
            sound.tones[0].amplitude = any(0, 20000);
            const std::vector<int16_t> piece = sound.take(any(0, 3) == 0 ? View::kMaxSamplesPerTick : kTickSamples);
            spectrum.emplace_back(look, piece);
            wave.emplace_back(look, piece);
            changed->tick(look, piece);
        }
        changed->settle(look);

        const auto replay = [&](const Ticks &ticks) {
            auto fresh = std::make_unique<Rig>();
            fresh->check_writes = false;
            fresh->open(with);
            fresh->settle(ticks.front().first);
            for (const auto &[at, piece] : ticks) {
                fresh->tick(at, piece);
            }
            fresh->settle(look);
            return fresh;
        };
        std::vector<uint16_t> expected = replay(spectrum)->pixels(with.area);
        if (look.wave && with.curve_height > 0) {
            const std::vector<uint16_t> of_wave = replay(wave)->pixels(with.area);
            std::copy_n(of_wave.begin(), with.area.width * with.curve_height, expected.begin());
        }
        TEST_ASSERT_EQUAL_HEX16_ARRAY(expected.data(), changed->pixels(with.area).data(), expected.size());
    }
}

// At the panel's rate the curve is new at every tick, and the waterfall still moves 30 rows a second
void the_waterfall_gets_30_rows_a_second() {
    const Look look = {.line_low_hz = 300, .line_high_hz = 2700};
    Sound sound{.tones = {{900, 3000}}, .noise = 1000};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kTall);
    rig->settle(look);
    const auto &waterfall = rig->taken[static_cast<size_t>(Pane::kWaterfall)];
    int copies = 0;
    constexpr int kSecond = kInputHz / kFrameSamples;  // 55 ticks
    for (int i = 0; i < kSecond; ++i) {
        rig->tick(look, sound.take(kFrameSamples));
        copies += !waterfall.empty();
        for (const Blit &b : waterfall) {
            TEST_ASSERT_TRUE(b.picture != rig->background.data());  // It is on the screen already
        }
    }
    TEST_ASSERT_INT_WITHIN(1, 30 * kSecond * static_cast<int>(kFrameSamples) / static_cast<int>(kInputHz), copies);
    rig->view->show_anew();
    rig->tick(look);
    TEST_ASSERT_EQUAL((copies + 1) / 2 * 2, waterfall.front().height);  // One row each, the ring first, in pairs
}

// The waveform moves sideways and would jerk
void the_waveform_in_the_curve_is_copied_at_every_tick() {
    const Look look = {.wave = true};
    Sound sound{.tones = {{900, 3000}}, .noise = 1000};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kSpectrum);
    rig->settle(look);
    for (int i = 0; i < 100; ++i) {
        rig->tick(look, sound.take(kFrameSamples));
        TEST_ASSERT_FALSE(rig->taken[static_cast<size_t>(Pane::kCurve)].empty());
    }
}

// After show_anew() and with another Look, as while the filter is turned, the curve is there in the same tick
void what_must_be_seen_is_in_the_curve_at_once() {
    Look look = {.line_low_hz = 300, .line_high_hz = 2700};
    Sound sound{.tones = {{900, 3000}}, .noise = 1000};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kSpectrum);
    rig->settle(look);
    const auto &curve = rig->taken[static_cast<size_t>(Pane::kCurve)];
    for (int after = 0; after < 4; ++after) {  // Wherever the curve's turn is
        play(*rig, look, sound, 10 + after);
        rig->view->show_anew();
        rig->tick(look, sound.take(kFrameSamples));
        TEST_ASSERT_FALSE(curve.empty());
    }
    for (int i = 0; i < 12; ++i) {
        look.line_low_hz += 40;
        look.line_high_hz -= 40;
        rig->tick(look, sound.take(kFrameSamples));
        TEST_ASSERT_FALSE(curve.empty());
        check_lines(*rig, look);
    }
}

// Its fall is that of the peak over the last lines, however often it is drawn
void the_curve_falls_as_soon_as_before() {
    const Look look = {.low_hz = 0, .high_hz = 3600};
    Sound sound{.tones = {{900, 8000}}, .noise = 30}, silence{.noise = 30};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kSpectrum);
    rig->settle(look);
    play(*rig, look, sound, 30);
    const int x = static_cast<int>(std::lround(column_of(kBelow, look, 900)));
    const int high = curve_height_at(*rig, x);
    TEST_ASSERT_GREATER_THAN(30, high);
    int ticks = 0;
    for (; ticks < 40 && curve_height_at(*rig, x) > high / 2; ++ticks) {
        rig->tick(look, silence.take(kFrameSamples));
    }
    // 12 lines of history and the 85 ms of the window, in ticks of 18 ms, and one that the curve may wait
    TEST_ASSERT_INT_WITHIN(3, 15, ticks);
    // With the finer bins the history is as long, and the window twice as long
    Look narrow = look;
    narrow.passband_low_hz = 700;
    narrow.passband_high_hz = 1100;
    rig->settle(narrow);
    play(*rig, narrow, sound, 30);
    const int as_high = curve_height_at(*rig, x);
    TEST_ASSERT_GREATER_THAN(30, as_high);
    for (ticks = 0; ticks < 40 && curve_height_at(*rig, x) > as_high / 2; ++ticks) {
        rig->tick(narrow, silence.take(kFrameSamples));
    }
    std::printf("finer: the curve halved in %d ticks\n", ticks);
    TEST_ASSERT_INT_WITHIN(4, 18, ticks);
}

// The rows of the waterfall over a fixed run, as one number
uint32_t rows_of_a_run(uint8_t averaging) {
    Look look = {.low_hz = 200,
                 .high_hz = 2800,
                 .passband_low_hz = 200,
                 .passband_high_hz = 2800,
                 .tuning = {.averaging = averaging, .flatten = true}};
    Sound sound{.tones = {{900, 3000}, {2100, 400}}, .noise = 600};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kSpectrum);
    rig->settle(look);
    uint32_t hash = 2166136261u;
    for (int i = 0; i < 240; ++i) {
        look.line_high_hz = i >= 100 && i < 140 ? 2600 - 5 * (i - 100) : -1;
        // Some ticks while the waterfall's copy is still under way
        rig->tick(look, sound.take(kFrameSamples), i % 7 == 3);
        for (int y = kCurve; y < kBelow.height; ++y) {
            for (int x = 0; x < kBelow.width; ++x) {
                hash = (hash ^ rig->at(x, y)) * 16777619u;
            }
        }
    }
    return hash;
}

// The waterfall does not change with how often the curve is drawn: without averaging this is what it gave when both
// were at every tick. With it, the rows are those of the soft averaging
void the_waterfall_is_as_it_was_with_the_curve_at_every_tick() {
    TEST_ASSERT_EQUAL_HEX32(0x0f00a3be, rows_of_a_run(0));
    TEST_ASSERT_EQUAL_HEX32(0x50931366, rows_of_a_run(2));
}

// The waterfalls over a run that changes the settings, at the speed of fast
uint32_t waterfalls_at_fast(bool averaged) {
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kLarge);
    Look look = {.low_hz = 200, .high_hz = 2800, .passband_low_hz = 200, .passband_high_hz = 2800};
    Sound sound{.tones = {{900, 3000}, {2100, 400}}, .noise = 600};
    uint32_t hash = 2166136261u;
    for (int i = 0; i < 400; ++i) {
        look.tuning.contrast = i < 100 ? 5 : i < 200 ? 9 : 2;
        look.tuning.averaging = static_cast<uint8_t>(averaged ? i / 100 : 0);
        look.tuning.flatten = i >= 300;
        look.transmit = i >= 150 && i < 180;
        look.covered_rows = i >= 220 && i < 250 ? 100 : 0;
        rig->tick(look, sound.take(i % 5 ? kFrameSamples : kTickSamples), i % 7 == 3);
        if (i % 3 == 0) {
            Area waterfall = kLarge.area;
            waterfall.top += kLarge.curve_height;
            waterfall.height = kLargeRows;
            for (const uint16_t pixel : rig->pixels(waterfall)) {
                hash = (hash ^ pixel) * 16777619u;
            }
        }
    }
    return hash;
}

// With the speed at fast and without averaging the waterfall is that from before there was a speed: this is what it
// was then, without its last row. With averaging it is that of the soft averaging
void fast_is_as_it_was_before_there_was_a_speed() {
    TEST_ASSERT_EQUAL_HEX32(0xcac0712b, waterfalls_at_fast(false));
    TEST_ASSERT_EQUAL_HEX32(0x962e5cef, waterfalls_at_fast(true));
}

// A row is the peak of two lines, so a short tone shows in whichever half of the row's time it comes
// The newest row of the waterfall, after the sound got 10 dB louder half a second ago
int row_after_more_gain(bool told) {
    Look look = {.low_hz = 0, .high_hz = 3000};
    look.af_gain = 100;
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kSpectrum);
    Sound sound{.noise = 100};
    play(*rig, look, sound, 90);
    sound.noise = 316;
    look.af_gain = told ? 130 : 100;
    play(*rig, look, sound, 15);
    int sum = 0;
    for (int x = 0; x < rig->place.area.width; ++x) {
        sum += brightness(rig->at(x, rig->place.curve_height));
    }
    return sum / rig->place.area.width;
}

void the_radios_af_gain_makes_the_noise_followed_fast() {
    const int as_is = row_after_more_gain(false), told = row_after_more_gain(true);
    TEST_ASSERT_LESS_THAN(as_is / 2, told);
}

void a_row_of_the_waterfall_is_the_peak_of_two_lines() {
    const Look look = {.low_hz = 0, .high_hz = 3000};  // 3000 Hz is one bin, at the right end
    constexpr size_t kBin = 3000 * kFftPoints / kRateHz;
    std::vector<int16_t> sound = Sound{.noise = 200}.take(kInputHz);
    constexpr size_t kRowSamples = 2 * kHop * kDecimation;
    for (size_t burst = 0; burst < 8; ++burst) {  // 4 ms, each an eighth of a row later
        const size_t at = 3 * kRowSamples * burst + burst * kRowSamples / 8;
        for (size_t i = at; i < at + 192; ++i) {
            sound[i] = static_cast<int16_t>(8000 * std::sin(2 * kPi * 3000 * i / kInputHz));
        }
    }
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kSpectrum);
    rig->settle(look);
    alignas(16) std::array<int16_t, kFinePoints> fft{};
    auto spectrum = std::make_unique<Spectrum>();
    spectrum->init(fft.data(), transform, nullptr);
    spectrum->set_scale(look.low_hz, look.high_hz);
    spectrum->set_source(Source::Radio);
    std::vector<uint8_t> levels;
    for (size_t at = 0; at + kFrameSamples <= sound.size(); at += kFrameSamples) {
        const std::span<const int16_t> piece(sound.data() + at, kFrameSamples);
        rig->tick(look, piece);
        for (std::span<const int16_t> in = piece; spectrum->feed(in);) {
            levels.push_back(spectrum->line()[kBin]);
        }
    }
    const int rows = static_cast<int>(levels.size() / 2);
    TEST_ASSERT_GREATER_THAN(25, rows);
    int first_stronger = 0, second_stronger = 0;
    for (int row = 0; row < rows; ++row) {
        const int first = levels[2 * row], second = levels[2 * row + 1];
        first_stronger += first > second + 20;
        second_stronger += second > first + 20;
        const int peak = std::max(0, std::max(first, second) - View::kPairRise);
        TEST_ASSERT_EQUAL_HEX16(rig->view->color_of(static_cast<uint8_t>(peak)),
                                rig->at(kBelow.width - 1, kCurve + rows - 1 - row));
    }
    TEST_ASSERT_GREATER_THAN(0, first_stronger);
    TEST_ASSERT_GREATER_THAN(0, second_stronger);
}

// The rows of the waterfall, the newest first. An odd one at the end of the area is not of it
std::vector<std::vector<uint16_t>> waterfall_rows(const Rig &rig) {
    std::vector<std::vector<uint16_t>> rows;
    for (int y = rig.place.curve_height; y < rig.place.area.height / 2 * 2; ++y) {
        rows.push_back(row_pixels(rig, y));
    }
    return rows;
}

// How many rows came on top, of at most two a tick. Those there were have moved down as they are
int rows_that_came(const std::vector<std::vector<uint16_t>> &before, const std::vector<std::vector<uint16_t>> &now) {
    for (int came = 0; came <= 2; ++came) {
        if (std::equal(now.begin() + came, now.end(), before.begin())) {
            return came;
        }
    }
    TEST_FAIL_MESSAGE("a row of the waterfall has changed, is lost or is there twice");
    return 0;
}

// Over four seconds, at the panel's rate and with the sound of so long a tick: the rows that came, and the copies
struct Rate {
    int rows = 0, copies = 0, curve_copies = 0;
};
Rate rate_of(Rig &rig, const Look &look, Sound &sound) {
    const auto &waterfall = rig.taken[static_cast<size_t>(Pane::kWaterfall)];
    Rate rate;
    auto before = waterfall_rows(rig);
    for (int i = 0; i < static_cast<int>(4 * kInputHz / kFrameSamples); ++i) {
        rig.tick(look, sound.take(kFrameSamples));
        const auto now = waterfall_rows(rig);
        const int came = rows_that_came(before, now);
        rate.rows += came;
        rate.copies += !waterfall.empty();
        rate.curve_copies += !rig.taken[static_cast<size_t>(Pane::kCurve)].empty();
        TEST_ASSERT_EQUAL_MESSAGE(came > 0, !waterfall.empty(), "a copy of the waterfall goes with a new row");
        before = now;
    }
    return rate;
}

// A look whose filter is so wide, around 800 Hz, with a scale that does not follow it, so that only the bins differ
Look filter_of(int width) {
    Look look = {.low_hz = 200, .high_hz = 2800};
    look.passband_low_hz = 800 - width / 2;
    look.passband_high_hz = 800 + width / 2;
    return look;
}

void a_narrow_filter_gets_the_finer_bins_until_it_is_well_wider() {
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->tick(filter_of(2400));
    TEST_ASSERT_FALSE(rig->view->fine());
    const std::array<std::pair<int, bool>, 9> turns = {{{700, false},
                                                        {650, false},
                                                        {600, true},
                                                        {250, true},
                                                        {650, true},
                                                        {700, true},
                                                        {750, false},
                                                        {650, false},
                                                        {500, true}}};
    for (const auto &[width, fine] : turns) {
        rig->tick(filter_of(width));
        TEST_ASSERT_EQUAL_MESSAGE(fine, rig->view->fine(), std::to_string(width).c_str());
    }
    rig->tick({.low_hz = 200, .high_hz = 2800});  // Edges not known
    TEST_ASSERT_FALSE(rig->view->fine());
}

void the_finer_bins_start_an_empty_waterfall() {
    Sound sound{.tones = {{800, 8000}}, .noise = 200};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    Look look = filter_of(2400);
    rig->settle(look);
    play(*rig, look, sound, 150);
    const int tone = static_cast<int>(std::lround(column_of(kBelow, look, 800)));
    const auto lit = [&rig, tone] {
        int count = 0;
        for (int y = kCurve + 3; y < kBelow.height; ++y) {
            count += rig->at(tone, y) != kBlack;
        }
        return count;
    };
    for (const int width : {500, 2400}) {
        TEST_ASSERT_GREATER_THAN(40, lit());
        look = filter_of(width);
        rig->tick(look, sound.take(View::kMaxSamplesPerTick));
        TEST_ASSERT_LESS_OR_EQUAL(1, lit());
        play(*rig, look, sound, 60);
    }
}

void a_finer_waterfall_gets_as_many_rows() {
    Look look = filter_of(500);
    look.line_low_hz = 300;
    look.line_high_hz = 2700;
    Sound sound{.tones = {{900, 3000}}, .noise = 1000};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kLarge);
    rig->settle(look);
    play(*rig, look, sound, 30);
    const Rate fast = rate_of(*rig, look, sound);
    look.tuning.speed = Speed::Slow;
    const Rate slow = rate_of(*rig, look, sound);
    std::printf("finer, in 4 s: fast %d rows, slow %d\n", fast.rows, slow.rows);
    TEST_ASSERT_INT_WITHIN(1, 120, fast.rows);
    TEST_ASSERT_INT_WITHIN(1, 60, slow.rows);
}

// One curve for each row, fast or slow, in a tick of its own: 30 or 15 a second. While the waterfall runs long 15. Also
// while the waterfall's copy is under way for good, without a waterfall, and with the finer bins
void the_curve_goes_with_the_rows() {
    const Place curve_only = {.area = {kBelow.left, kBelow.top, kBelow.width, kCurve}, .curve_height = kCurve};
    const std::array<std::pair<Speed, int>, 4> speeds = {
        {{Speed::Fast, 120}, {Speed::Slow, 60}, {Speed::Long, 60}, {Speed::Rapid, 120}}};
    for (const auto &[speed, expected] : speeds) {
        for (const auto &[place, copying] :
             {std::pair{kSpectrum, false}, std::pair{kSpectrum, true}, std::pair{curve_only, false}}) {
            for (const int width : {2400, 500}) {
                Look look = filter_of(width);
                look.tuning.speed = speed;
                Sound sound{.tones = {{900, 3000}}, .noise = 1000};
                auto rig = std::make_unique<Rig>();
                rig->check_writes = false;
                rig->open(place);
                rig->settle(look);
                play(*rig, look, sound, 4);
                int copies = 0, together = 0, rows = 0, last = 0, longest = 0;
                for (int i = 0; i < static_cast<int>(4 * kInputHz / kFrameSamples); ++i) {
                    rig->tick(look, sound.take(kFrameSamples), copying);
                    const bool row = !rig->taken[static_cast<size_t>(Pane::kWaterfall)].empty();
                    rows += row;
                    if (rig->taken[static_cast<size_t>(Pane::kCurve)].empty()) {
                        continue;
                    }
                    longest = std::max(longest, i - last);
                    last = i;
                    ++copies;
                    together += !copying && row;
                }
                char message[100];
                std::snprintf(message, sizeof(message), "speed %d, %d Hz, held up %d, height %d: %d curves, %d with",
                              static_cast<int>(speed), width, copying, place.area.height, copies, together);
                TEST_ASSERT_INT_WITHIN_MESSAGE(2, expected, copies, message);
                const bool often = speed == Speed::Fast || speed == Speed::Rapid;
                TEST_ASSERT_LESS_OR_EQUAL_MESSAGE(often ? 3 : 5, longest, message);
                // Only where two rows come in two ticks running, and a long row does not always have its curve apart
                TEST_ASSERT_LESS_OR_EQUAL_MESSAGE(often ? 25 : 8, together, message);
                if (speed != Speed::Long && !copying && place.area.height > kCurve) {
                    TEST_ASSERT_INT_WITHIN_MESSAGE(2, copies, rows, message);
                }
            }
        }
    }
}

void a_slow_waterfall_gets_half_the_rows_and_copies() {
    Look look = {.line_low_hz = 300, .line_high_hz = 2700};
    Sound sound{.tones = {{900, 3000}}, .noise = 1000};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kLarge);
    rig->settle(look);
    play(*rig, look, sound, 30);
    const Rate fast = rate_of(*rig, look, sound);
    look.tuning.speed = Speed::Slow;
    const Rate slow = rate_of(*rig, look, sound);
    look.tuning.speed = Speed::Fast;
    const Rate again = rate_of(*rig, look, sound);
    std::printf("in 4 s: fast %d rows, %d copies, %d of the curve; slow %d, %d, %d\n", fast.rows, fast.copies,
                fast.curve_copies, slow.rows, slow.copies, slow.curve_copies);
    for (const Rate &rate : {fast, again}) {
        TEST_ASSERT_INT_WITHIN(1, 120, rate.rows);
        TEST_ASSERT_EQUAL(rate.rows, rate.copies);
    }
    TEST_ASSERT_INT_WITHIN(1, 60, slow.rows);
    TEST_ASSERT_EQUAL(slow.rows, slow.copies);
    // One curve a row
    TEST_ASSERT_INT_WITHIN(2, 120, fast.curve_copies);
    TEST_ASSERT_INT_WITHIN(2, 60, slow.curve_copies);
}

// The sound as the rows of a waterfall are made of it: the level of each line in the bin at the right end of
// 0 to 3000 Hz
struct Lines {
    alignas(16) std::array<int16_t, kFinePoints> fft{};
    std::unique_ptr<Spectrum> spectrum = std::make_unique<Spectrum>();

    explicit Lines(const Look &look) {
        spectrum->init(fft.data(), transform, nullptr);
        spectrum->set_scale(look.low_hz, look.high_hz);
        spectrum->set_source(Source::Radio);
        spectrum->set_tuning(look);
    }
    std::vector<uint8_t> take(std::span<const int16_t> in) {
        std::vector<uint8_t> levels;
        while (spectrum->feed(in)) {
            levels.push_back(spectrum->line()[3000 * kFftPoints / kRateHz]);
        }
        return levels;
    }
};

// A click of 1 ms is strongest in one line of a row, and shows wherever in the row it comes
void a_slow_row_is_the_peak_of_four_lines() {
    const Look look = {.low_hz = 0, .high_hz = 3000, .tuning = {.speed = Speed::Slow}};
    constexpr size_t kRowSamples = 4 * kHop * kDecimation;
    constexpr size_t kClicks = 16;
    std::vector<int16_t> sound = Sound{.noise = 60}.take((5 * kClicks + 1) * kRowSamples);
    for (size_t click = 0; click < kClicks; ++click) {  // Each a sixteenth of a row later than the one before
        const size_t at = 5 * kRowSamples * click + click * kRowSamples / kClicks;
        for (size_t i = at; i < at + 48; ++i) {
            sound[i] = static_cast<int16_t>(30000 * std::sin(2 * kPi * 3000 * i / kInputHz));
        }
    }
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kSpectrum);
    rig->settle(look);
    Lines lines(look);
    std::vector<uint8_t> levels;
    for (size_t at = 0; at + kFrameSamples <= sound.size(); at += kFrameSamples) {
        const std::span<const int16_t> piece(sound.data() + at, kFrameSamples);
        rig->tick(look, piece);
        const std::vector<uint8_t> more = lines.take(piece);
        levels.insert(levels.end(), more.begin(), more.end());
    }
    const int rows = static_cast<int>(levels.size() / 4);
    TEST_ASSERT_GREATER_THAN(25, rows);
    std::array<int, 4> strongest{};  // How often each of the four was the one that made the row
    int shown = 0;
    for (int row = 0; row < rows; ++row) {
        const auto first = levels.begin() + 4 * row;
        const auto largest = std::max_element(first, first + 4);
        const int peak = std::max(0, *largest - View::kFourRise[0]);
        TEST_ASSERT_EQUAL_HEX16(rig->view->color_of(static_cast<uint8_t>(peak)),
                                rig->at(kBelow.width - 1, kCurve + rows - 1 - row));
        if (*largest > 120) {
            ++strongest[largest - first];
            shown += brightness(rig->at(kBelow.width - 1, kCurve + rows - 1 - row)) > 40;
        }
    }
    TEST_ASSERT_GREATER_OR_EQUAL(static_cast<int>(kClicks), shown);
    for (const int times : strongest) {
        TEST_ASSERT_GREATER_THAN(0, times);
    }
}

// Twice the rows of a fast one in as many copies, which take long. The curve is as with Fast. More is written only for
// the rows themselves, each twice into the ring
void a_rapid_waterfall_gets_twice_the_rows_in_as_many_copies() {
    Look look = {.line_low_hz = 300, .line_high_hz = 2700};
    Sound sound{.tones = {{900, 3000}}, .noise = 1000};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kLarge);
    rig->settle(look);
    play(*rig, look, sound, 4);
    const auto second_of = [&](Speed speed) {
        look.tuning.speed = speed;
        play(*rig, look, sound, 30);
        struct {
            int rows = 0, copies = 0, curve_copies = 0;
            size_t written = 0;
        } in;
        auto before = waterfall_rows(*rig);
        for (int i = 0; i < static_cast<int>(10 * kInputHz / kFrameSamples); ++i) {
            rig->tick(look, sound.take(kFrameSamples));
            const auto now = waterfall_rows(*rig);
            in.rows += rows_that_came(before, now);
            in.copies += !rig->taken[static_cast<size_t>(Pane::kWaterfall)].empty();
            in.curve_copies += !rig->taken[static_cast<size_t>(Pane::kCurve)].empty();
            in.written += rig->view->written();
            before = now;
        }
        in.rows /= 10;
        in.copies /= 10;
        in.curve_copies /= 10;
        in.written /= 10;
        char message[120];
        std::snprintf(message, sizeof(message), "speed %d: %d rows, %d copies, %d curve copies, %d bytes a second",
                      static_cast<int>(speed), in.rows, in.copies, in.curve_copies, static_cast<int>(in.written));
        std::puts(message);
        return in;
    };
    const auto fast = second_of(Speed::Fast);
    const auto rapid = second_of(Speed::Rapid);
    TEST_ASSERT_INT_WITHIN(1, 30, fast.rows);
    TEST_ASSERT_INT_WITHIN(2, 60, rapid.rows);
    TEST_ASSERT_INT_WITHIN(1, fast.copies, rapid.copies);
    TEST_ASSERT_INT_WITHIN(1, fast.curve_copies, rapid.curve_copies);
    const int more = 30 * 4 * kLarge.area.width * static_cast<int>(sizeof(uint16_t));
    TEST_ASSERT_INT_WITHIN(more / 4, more, static_cast<int>(rapid.written) - static_cast<int>(fast.written));
}

// The lines of the finer bins come 30 times a second: no more rows than that
void a_rapid_waterfall_of_finer_bins_is_as_a_fast_one() {
    std::array<std::vector<uint16_t>, 2> screens;
    for (const Speed speed : {Speed::Fast, Speed::Rapid}) {
        Look look = filter_of(500);
        look.tuning = {.averaging = 2, .speed = speed};
        Sound sound{.tones = {{900, 3000}}, .noise = 1000};
        auto rig = std::make_unique<Rig>();
        rig->check_writes = false;
        rig->open(kSpectrum);
        rig->settle(look);
        play(*rig, look, sound, 100);
        screens[speed == Speed::Rapid] = rig->screen;
    }
    TEST_ASSERT_TRUE(screens[0] == screens[1]);
}

// The mean brightness of a waterfall of noise, in dB above black
double noise_db(const Look &look) {
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kSpectrum);
    // A color of the palette stands for a few levels: their middle
    std::vector<double> sum(65536, 0), count(65536, 0);
    for (int level = 0; level < 256; ++level) {
        sum[rig->view->color_of(static_cast<uint8_t>(level))] += level;
        count[rig->view->color_of(static_cast<uint8_t>(level))] += 1;
    }
    rig->settle(look);
    Sound sound{.noise = 500};
    play(*rig, look, sound, 420);  // Slow, the waterfall has been filled once before what counts
    double levels = 0;
    size_t pixels = 0;
    std::vector<std::vector<uint16_t>> rows = waterfall_rows(*rig);
    if (look.tuning.speed == Speed::Long) {
        rows.resize(24);  // Of the 28 that came in this time, the others still black
    }
    for (const std::vector<uint16_t> &row : rows) {
        for (const uint16_t pixel : row) {
            TEST_ASSERT_TRUE(count[pixel] > 0);
            levels += sum[pixel] / count[pixel];
            ++pixels;
        }
    }
    return levels / pixels * range_db(look.tuning.contrast) / 255;
}

// Rows of one finer line, or of two when slow: the noise is as dark as with the usual bins, within 1 dB
void the_noise_of_a_finer_waterfall_is_as_dark() {
    constexpr std::array<std::pair<int, int>, 3> kGainContrast = {{{0, 5}, {10, 8}, {6, 5}}};
    for (uint8_t averaging = 0; averaging < 4; ++averaging) {
        for (const auto &[gain, contrast] : kGainContrast) {
            for (const bool slow : {false, true}) {
                Look look = filter_of(2400);
                look.tuning = {.gain_db = static_cast<int8_t>(gain), .contrast = static_cast<uint8_t>(contrast),
                               .averaging = averaging,
                               .speed = slow ? Speed::Slow : Speed::Fast};
                const double usual = noise_db(look);
                Look narrow = filter_of(500);
                narrow.tuning = look.tuning;
                const double fine = noise_db(narrow);
                char message[120];
                std::snprintf(message, sizeof(message),
                              "averaging %d, gain %d, contrast %d, %s: usual %.2f, finer %.2f dB", averaging, gain,
                              contrast, slow ? "slow" : "fast", usual, fine);
                std::puts(message);
                TEST_ASSERT_DOUBLE_WITHIN_MESSAGE(1.0, usual, fine, message);
            }
        }
    }
}

void the_noise_of_a_slow_waterfall_is_as_dark_as_that_of_a_fast_one() {
    // As the picture comes, and with a black level that shows more of the noise, up to all of it
    constexpr std::array<std::pair<int, int>, 4> kGainContrast = {{{0, 5}, {6, 5}, {12, 5}, {6, 9}}};
    for (uint8_t averaging = 0; averaging < 4; ++averaging) {
        for (const auto &[gain, contrast] : kGainContrast) {
            Look look = {.low_hz = 200, .high_hz = 2800};
            look.tuning = {.gain_db = static_cast<int8_t>(gain), .contrast = static_cast<uint8_t>(contrast),
                           .averaging = averaging};
            const double fast = noise_db(look);
            look.tuning.speed = Speed::Slow;
            const double slow = noise_db(look);
            char message[120];
            std::snprintf(message, sizeof(message), "averaging %d, gain %d, contrast %d: fast %.2f dB, slow %.2f dB",
                          averaging, gain, contrast, fast, slow);
            std::puts(message);
            TEST_ASSERT_DOUBLE_WITHIN_MESSAGE(0.5, fast, slow, message);
        }
    }
}

void the_noise_of_a_rapid_waterfall_is_as_dark_as_that_of_a_fast_one() {
    constexpr std::array<std::pair<int, int>, 4> kGainContrast = {{{0, 5}, {6, 5}, {12, 5}, {6, 9}}};
    for (uint8_t averaging = 0; averaging < 4; ++averaging) {
        for (const auto &[gain, contrast] : kGainContrast) {
            Look look = {.low_hz = 200, .high_hz = 2800};
            look.tuning = {.gain_db = static_cast<int8_t>(gain), .contrast = static_cast<uint8_t>(contrast),
                           .averaging = averaging};
            const double fast = noise_db(look);
            look.tuning.speed = Speed::Rapid;
            const double rapid = noise_db(look);
            char message[120];
            std::snprintf(message, sizeof(message), "averaging %d, gain %d, contrast %d: fast %.2f dB, rapid %.2f dB",
                          averaging, gain, contrast, fast, rapid);
            std::puts(message);
            TEST_ASSERT_DOUBLE_WITHIN_MESSAGE(averaging == 0 ? 1.0 : 0.5, fast, rapid, message);
        }
    }
}

// Cleaning works on each line, so a row of one line is cleaned as the peak of two is. With the passband Flatten takes
// the lift of the treble out, which would otherwise stand above the noise
void a_rapid_waterfall_is_cleaned_too() {
    Look look = {.low_hz = 200, .high_hz = 2800, .passband_low_hz = 200, .passband_high_hz = 2800};
    look.tuning = {.gain_db = 6, .flatten = true, .speed = Speed::Rapid};
    const double rapid = noise_db(look);
    look.tuning.cleaning = 2;
    const double cleaned = noise_db(look);
    look.tuning.speed = Speed::Fast;
    const double fast = noise_db(look);
    char message[120];
    std::snprintf(message, sizeof(message), "noise: rapid %.2f dB, cleaned %.2f dB, a cleaned fast one %.2f dB", rapid,
                  cleaned, fast);
    std::puts(message);
    TEST_ASSERT_TRUE_MESSAGE(cleaned < 0.25 * rapid, message);
    TEST_ASSERT_DOUBLE_WITHIN_MESSAGE(0.3, fast, cleaned, message);
}

// The mean power of the noise, which a long row shows, against the peak of two lines: with a narrow filter and with a
// wide one, whose resolution Long changes
void the_noise_of_a_long_waterfall_is_as_dark_as_that_of_a_fast_one() {
    constexpr std::array<std::pair<int, int>, 4> kGainContrast = {{{0, 5}, {10, 8}, {6, 5}, {12, 5}}};
    for (uint8_t averaging = 0; averaging < 4; ++averaging) {
        for (const auto &[gain, contrast] : kGainContrast) {
            for (const int width : {2400, 500}) {
                Look look = filter_of(width);
                look.tuning = {.gain_db = static_cast<int8_t>(gain), .contrast = static_cast<uint8_t>(contrast),
                               .averaging = averaging};
                const double fast = noise_db(look);
                look.tuning.speed = Speed::Long;
                const double slow = noise_db(look);
                char message[120];
                std::snprintf(message, sizeof(message),
                              "averaging %d, gain %d, contrast %d, %d Hz: fast %.2f dB, long %.2f dB", averaging, gain,
                              contrast, width, fast, slow);
                std::puts(message);
                TEST_ASSERT_DOUBLE_WITHIN_MESSAGE(0.5, fast, slow, message);
            }
        }
    }
}

// Of each pixel of a row, its level above black in dB, as the palette tells it
std::vector<double> levels_of(const Rig &rig, const std::vector<uint16_t> &row, int contrast) {
    std::vector<double> sum(65536, 0), count(65536, 0), out;
    for (int level = 0; level < 256; ++level) {
        sum[rig.view->color_of(static_cast<uint8_t>(level))] += level;
        count[rig.view->color_of(static_cast<uint8_t>(level))] += 1;
    }
    for (const uint16_t pixel : row) {
        TEST_ASSERT_TRUE(count[pixel] > 0);
        out.push_back(sum[pixel] / count[pixel] * range_db(contrast) / 255);
    }
    return out;
}

void a_long_waterfall_holds_over_a_minute() {
    Look look = filter_of(2400);
    Sound sound{.tones = {{900, 3000}}, .noise = 1000};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kLarge);
    rig->settle(look);
    look.tuning.speed = Speed::Long;
    rig->tick(look);
    TEST_ASSERT_TRUE(rig->view->fine());
    play(*rig, look, sound, 30);
    const Rate rate = rate_of(*rig, look, sound);
    const double seconds = kLargeRows / (rate.rows / 4.0);
    std::printf("long, in 4 s: %d rows, %d copies; the large one holds %.0f s\n", rate.rows, rate.copies, seconds);
    TEST_ASSERT_INT_WITHIN(1, 15, rate.rows);
    TEST_ASSERT_GREATER_THAN(60, static_cast<int>(seconds));
}

// After a change that empties the waterfall, and after one that does not
void a_change_to_long_and_back_does_not_wait_for_rows() {
    for (const int width : {2400, 500}) {
        Look look = filter_of(width);
        Sound sound{.tones = {{800, 3000}}, .noise = 1000};
        auto rig = std::make_unique<Rig>();
        rig->check_writes = false;
        rig->open(kSpectrum);
        rig->settle(look);
        for (const Speed speed : {Speed::Fast, Speed::Long, Speed::Fast, Speed::Long, Speed::Slow}) {
            const bool was_fine = rig->view->fine();
            const bool change = speed != look.tuning.speed;
            const auto before = waterfall_rows(*rig);
            look.tuning.speed = speed;
            rig->tick(look, sound.take(kTickSamples));
            // With the narrow filter the bins are the same, so the rows stay
            if (change && width == 500) {
                TEST_ASSERT_EQUAL(was_fine, rig->view->fine());
                TEST_ASSERT_TRUE(before[0] == waterfall_rows(*rig)[rows_that_came(before, waterfall_rows(*rig))]);
            }
            const auto at = waterfall_rows(*rig);
            int ticks = 1;
            while (rows_that_came(at, waterfall_rows(*rig)) == 0 && ticks < 100) {
                rig->tick(look, sound.take(kTickSamples));
                ++ticks;
            }
            // A row of the long speed takes 267 ms
            TEST_ASSERT_LESS_OR_EQUAL(speed == Speed::Long ? 17 : 6, ticks);
            play(*rig, look, sound, 60);
        }
    }
}

// The mean of the power: a steady tone is as bright as when fast, a burst is not, and the noise is calmer
void a_long_row_is_the_mean_of_its_power() {
    const auto tone_at = [](Speed speed, size_t on, size_t period) {
        Look look = filter_of(500);  // The finer bins at both speeds
        look.tuning = {.gain_db = -6, .speed = speed};
        auto rig = std::make_unique<Rig>();
        rig->check_writes = false;
        rig->open(kSpectrum);
        rig->settle(look);
        Sound tone{.tones = {{800, 3000}}, .noise = 0}, noise{.noise = 300};
        const int column = static_cast<int>(std::lround(column_of(kBelow, look, 800)));
        double brightest = 0;
        for (size_t i = 0; i < 300; ++i) {
            std::vector<int16_t> mixed = noise.take(kTickSamples);
            const std::vector<int16_t> keyed = tone.take(kTickSamples);
            if (i % period < on) {
                for (size_t k = 0; k < mixed.size(); ++k) {
                    mixed[k] = static_cast<int16_t>(mixed[k] + keyed[k]);
                }
            }
            rig->tick(look, mixed);
            if (i >= 100) {
                const auto levels = levels_of(*rig, waterfall_rows(*rig)[0], look.tuning.contrast);
                brightest = std::max(brightest, *std::max_element(levels.begin() + column - 4,
                                                                  levels.begin() + column + 5));
            }
        }
        return brightest;
    };
    const double fast = tone_at(Speed::Fast, 1, 1), slow = tone_at(Speed::Long, 1, 1);
    // 90 ms of tone every 900 ms
    const double fast_burst = tone_at(Speed::Fast, 5, 50), long_burst = tone_at(Speed::Long, 5, 50);
    std::printf("steady tone: fast %.1f dB, long %.1f dB; a burst: fast %.1f dB, long %.1f dB\n", fast, slow,
                fast_burst, long_burst);
    TEST_ASSERT_DOUBLE_WITHIN(1.5, fast, slow);
    TEST_ASSERT_DOUBLE_WITHIN(2.0, fast, fast_burst);
    TEST_ASSERT_TRUE(long_burst < slow - 4);

    const auto scatter = [](Speed speed) {
        // A scale too narrow for the lift, whose slope would count as scatter
        Look look = {.low_hz = 200, .high_hz = 1600, .passband_low_hz = 200, .passband_high_hz = 1600};
        look.tuning = {.gain_db = 10, .contrast = 8, .speed = speed};
        auto rig = std::make_unique<Rig>();
        rig->check_writes = false;
        rig->open(kSpectrum);
        rig->settle(look);
        Sound sound{.noise = 500};
        play(*rig, look, sound, 420);
        const auto levels = levels_of(*rig, waterfall_rows(*rig)[0], look.tuning.contrast);
        const double mean = std::accumulate(levels.begin(), levels.end(), 0.0) / levels.size();
        double square = 0;
        for (const double level : levels) {
            square += (level - mean) * (level - mean);
        }
        return std::sqrt(square / levels.size());
    };
    const double fast_scatter = scatter(Speed::Fast), long_scatter = scatter(Speed::Long);
    std::printf("the noise scatters: fast %.1f dB, long %.1f dB\n", fast_scatter, long_scatter);
    // The lines of a row overlap, so it is not the mean of as many as it has
    TEST_ASSERT_TRUE(long_scatter < 0.75 * fast_scatter);
}

// The microphone while it is shut: nothing is heard, and nothing is painted
void a_long_waterfall_of_digital_silence_stays_black() {
    Look look = filter_of(2400);
    look.tuning = {.gain_db = 10, .speed = Speed::Long};
    Sound sound{.noise = 500};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kSpectrum);
    rig->settle(look);
    play(*rig, look, sound, 200);
    const std::vector<int16_t> silence(kTickSamples, 0);
    for (int i = 0; i < 100; ++i) {
        rig->tick(look, silence);
    }
    const std::vector<uint16_t> newest = waterfall_rows(*rig)[0];
    for (const uint16_t pixel : newest) {
        TEST_ASSERT_EQUAL_HEX16(kBlack, pixel);
    }
}

// Changed at any point of a row, both ways, also while a copy is under way: the rows that are there stay, each line of
// the sound goes into one row, and what is learned of the sound stays. The curve shows what that of a view that never
// changes shows
void a_change_of_speed_leaves_the_waterfall_and_the_noise_as_they_are() {
    Look look = {.low_hz = 0, .high_hz = 3000, .passband_low_hz = 0, .passband_high_hz = 3000};
    look.tuning = {.averaging = 1, .flatten = true};
    Look steady = look;
    auto rig = std::make_unique<Rig>();
    auto other = std::make_unique<Rig>();
    rig->check_writes = other->check_writes = false;
    rig->open(kSpectrum);
    other->open(kSpectrum);
    rig->settle(look);
    other->settle(steady);
    Lines lines(look);
    Sound sound{.tones = {{900, 3000}}, .noise = 800};
    std::mt19937 random(11);
    std::vector<uint16_t> expected;  // The right end of each row that is due, the oldest first
    int made_of = 0, peak = 0, copying = 0, slow_rows = 0;
    std::array<int, 5> rows_of{};
    auto before = waterfall_rows(*rig);
    for (int i = 0; i < 900; ++i) {
        if (random() % 9 == 0) {
            look.tuning.speed = look.tuning.speed == Speed::Slow ? Speed::Fast : Speed::Slow;
        }
        if (copying == 0 && random() % 20 == 0) {
            copying = 1 + random() % 3;
        }
        // A little less than a line a tick, so that changes come after each number of lines
        const std::vector<int16_t> piece = sound.take(i < 600 ? 600 : kFrameSamples);
        for (const uint8_t level : lines.take(piece)) {
            peak = std::max<int>(peak, level);
            if (++made_of >= (look.tuning.speed == Speed::Slow ? 4 : 2)) {
                const int rise = made_of > 2 ? View::kFourRise[look.tuning.averaging] : View::kPairRise;
                expected.push_back(rig->view->color_of(static_cast<uint8_t>(std::max(0, peak - rise))));
                ++rows_of[made_of];
                slow_rows += look.tuning.speed == Speed::Slow;
                made_of = peak = 0;
            }
        }
        rig->tick(look, piece, copying > 0);
        other->tick(steady, piece);
        const bool waits = copying > 0;
        copying -= waits;
        const auto now = waterfall_rows(*rig);
        if (!waits) {
            rows_that_came(before, now);
            before = now;
        }
        if (i % 25 == 24) {
            // The curve goes at the pace of its own speed: drawn anew, both show all that has come
            rig->view->show_anew();
            other->view->show_anew();
            for (int settle = 0; settle < 6; ++settle) {
                rig->tick(look);
                other->tick(steady);
            }
            copying = 0;
            before = waterfall_rows(*rig);
            const Area curve = {kBelow.left, kBelow.top, kBelow.width, kCurve};
            TEST_ASSERT_TRUE_MESSAGE(rig->pixels(curve) == other->pixels(curve), "the curve differs");
            const int shown = std::min<int>(expected.size(), before.size());
            for (int row = 0; row < shown; ++row) {
                TEST_ASSERT_EQUAL_HEX16(expected[expected.size() - 1 - row], before[row].back());
            }
        }
    }
    TEST_ASSERT_GREATER_THAN(60, slow_rows);
    TEST_ASSERT_GREATER_THAN(10, rows_of[3]);  // Changed to fast after two lines of a slow row
    TEST_ASSERT_GREATER_THAN(50, rows_of[2]);
    TEST_ASSERT_GREATER_THAN(50, rows_of[4]);
}

void the_largest_places_fit_and_a_row_more_does_not() {
    auto rig = std::make_unique<Rig>();
    for (const Place &place : {kLarge, kMiddle, kTall}) {
        rig->open(place);
        rig->settle({});
        TEST_ASSERT_EQUAL(place.area.height, rig->blits().back().to_y + rig->blits().back().height - place.area.top);
    }
    Place higher = kLarge;
    higher.area.height = View::kMaxHeight + 1;
    TEST_ASSERT_FALSE(rig->view->open(higher));
}

// It begins and ends at an even row of the screen: the curve gives a row to it, and the last of the area stays
// background with the lines
void the_waterfall_lies_at_even_rows() {
    for (const int top : {352, 353}) {
        for (const int height : {294, 295}) {
            const Place place = {.area = {.left = 24, .top = top, .width = 1232, .height = height},
                                 .curve_height = kCurve};
            const Look look = {.line_low_hz = 300, .line_high_hz = 2700};
            Sound sound{.noise = 3000};
            auto rig = std::make_unique<Rig>();
            rig->check_writes = false;
            rig->open(place);
            rig->settle(look);
            play(*rig, look, sound, 300);
            const int first = top + kCurve - top % 2, end = (top + height) / 2 * 2;
            const auto lit = [&](int y) {
                return std::count_if(&rig->screen[size_t(y) * kScreenWidth + 24],
                                     &rig->screen[size_t(y) * kScreenWidth + 24 + 1232],
                                     [](uint16_t pixel) { return pixel != kBlack; });
            };
            const int line = static_cast<int>(std::lround(column_of(place.area, look, 300))) + 24;
            TEST_ASSERT_EQUAL_HEX16(kRuleColor, rig->screen[size_t(first - 1) * kScreenWidth + 24]);
            for (int y = first; y < top + height; ++y) {
                if (y < end) {
                    TEST_ASSERT_GREATER_THAN(300, lit(y));
                } else {
                    TEST_ASSERT_EQUAL(4, lit(y));
                }
                TEST_ASSERT_EQUAL_HEX16(kFilterColor, rig->screen[size_t(y) * kScreenWidth + line]);
            }
        }
    }
    auto rig = std::make_unique<Rig>();
    TEST_ASSERT_FALSE(rig->view->open({.area = {.left = 24, .top = 353, .width = 1232, .height = 294}}));
}

// All of the waterfall, and in the same tick the lines of the filter move and the waveform goes on: what a tick may
// write at most, which Rig::tick() checks
void a_full_waterfall_and_moving_lines_stay_within_what_a_tick_may_write() {
    for (const Place &place : {kLarge, Place{.area = kLarge.area, .curve_height = 0}}) {
        Sound sound{.tones = {{900, 3000}}, .noise = 1000};
        auto rig = std::make_unique<Rig>();
        rig->open(place);
        Look look = {.wave = true, .line_low_hz = 300, .line_high_hz = 2700, .pitch_hz = 700};
        rig->settle(look);
        rig->check_writes = false;
        for (int i = 0; i < 200; ++i) {
            rig->tick(look, sound.take(View::kMaxSamplesPerTick));
        }
        rig->check_writes = true;
        for (int i = 0; i < 40; ++i) {
            look.line_low_hz = 300 + 40 * (i % 7);
            look.line_high_hz = 2700 - 40 * (i % 5);
            look.pitch_hz = 700 + 20 * (i % 3);
            rig->tick(look, sound.take(View::kMaxSamplesPerTick));
        }
    }
}

// A strip over the lowest rows: nothing is copied there, the waterfall goes on behind it, and all is right after
void covered_rows_are_left_alone_and_their_history_is_kept() {
    for (const Place &place : {kLarge, kMiddle}) {
        for (const int rows : {0, 38 + place.area.height % 2, 94 + place.area.height % 2}) {  // To an even row
            Sound sound{.tones = {{700, 12000}, {2100, 6000}}, .noise = 1500};
            auto rig = std::make_unique<Rig>();
            auto open = std::make_unique<Rig>();  // Never covered
            rig->check_writes = open->check_writes = false;
            rig->open(place);
            open->open(place);
            Look look = {.line_low_hz = 300, .line_high_hz = 2700};
            rig->settle(look);
            open->settle(look);
            const auto both = [&](int ticks) {
                for (int i = 0; i < ticks; ++i) {
                    const std::vector<int16_t> piece = sound.take(kTickSamples);
                    Look covered = look;
                    covered.covered_rows = rows;
                    rig->tick(covered, piece);
                    open->tick(look, piece);
                }
            };
            rig->draw_over(rows);
            both(40);
            look.line_high_hz = 2100;  // The lines move below the strip too
            both(40);
            const Area strip = {place.area.left, place.area.top + place.area.height - rows, place.area.width, rows};
            const std::vector<uint16_t> under = rig->pixels(strip);
            TEST_ASSERT_TRUE(std::all_of(under.begin(), under.end(), [](uint16_t pixel) { return pixel == kUnder; }));
            int height = 0;
            for (const Blit &b : rig->blits()) {
                height += b.height;
            }
            TEST_ASSERT_EQUAL(place.area.height - rows, height);  // Less to copy

            const std::vector<int16_t> piece = sound.take(kTickSamples);
            rig->tick(look, piece);
            open->tick(look, piece);
            for (int i = 0; i < 2; ++i) {  // The curve may be a tick behind
                rig->tick(look);
                open->tick(look);
            }
            TEST_ASSERT_TRUE(rig->pixels(place.area) == open->pixels(place.area));
        }
    }
}

// The strip opens, or closes again, while a copy of the waterfall is under way, and no new row comes
void covered_rows_change_while_a_copy_is_under_way() {
    Sound sound{.tones = {{700, 12000}}, .noise = 1500};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kLarge);
    Look look = {};
    rig->settle(look);
    play(*rig, look, sound, 30);
    rig->tick(look);  // The curve may be a tick behind
    rig->tick(look);
    const std::vector<uint16_t> whole = rig->pixels(kLarge.area);
    const auto &waterfall = rig->taken[static_cast<size_t>(Pane::kWaterfall)];

    look.covered_rows = 95;
    rig->draw_over(95);
    rig->tick(look, {}, true);
    rig->tick(look);
    TEST_ASSERT_TRUE(waterfall.empty() || waterfall.back().to_y + waterfall.back().height <= 647 - 95);

    look.covered_rows = 0;
    rig->tick(look);
    TEST_ASSERT_TRUE(whole == rig->pixels(kLarge.area));

    look.covered_rows = 39;  // Opens and closes within one copy
    rig->draw_over(39);
    rig->tick(look, {}, true);
    look.covered_rows = 0;
    rig->draw_over(39);  // LVGL paints what the strip leaves
    rig->tick(look, {}, true);
    rig->tick(look);
    TEST_ASSERT_TRUE(whole == rig->pixels(kLarge.area));
}

void covered_rows_outside_the_area_are_clamped() {
    Sound sound{.tones = {{700, 12000}}, .noise = 1500};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kMiddle);
    Look look = {};
    rig->settle(look);
    play(*rig, look, sound, 30);
    rig->tick(look);  // The curve may be a tick behind
    rig->tick(look);
    const std::vector<uint16_t> whole = rig->pixels(kMiddle.area);
    look.covered_rows = -5;
    rig->tick(look);
    TEST_ASSERT_TRUE(whole == rig->pixels(kMiddle.area));
    look.covered_rows = 100000;
    rig->draw_over(kMiddle.area.height);
    rig->tick(look);
    TEST_ASSERT_TRUE(rig->blits().empty());
    look.covered_rows = 0;
    rig->tick(look);
    TEST_ASSERT_TRUE(whole == rig->pixels(kMiddle.area));
}

// While a copy of the waterfall is under way, nothing it reads is drawn into: the new rows and the lines wait, and
// none is lost
void nothing_is_drawn_into_what_a_copy_still_reads() {
    for (const Place &place : {kSpectrum, kTall, Place{.area = kTall.area, .curve_height = 0}}) {
        std::mt19937 random(5);
        const auto any = [&](int from, int to) { return std::uniform_int_distribution<int>(from, to)(random); };
        Sound sound{.tones = {{700, 12000}, {2100, 6000}}, .noise = 1500};
        auto rig = std::make_unique<Rig>();
        auto plain = std::make_unique<Rig>();  // Its copies take no time
        plain->check_writes = false;
        rig->open(place);
        plain->open(place);
        Look look = {.line_low_hz = 300, .line_high_hz = 2700, .pitch_hz = 700};
        rig->settle(look);
        plain->settle(look);
        const auto read = [&] {
            std::vector<uint16_t> pixels;
            for (const Blit &b : rig->taken[static_cast<size_t>(Pane::kWaterfall)]) {
                for (int y = 0; y < b.height; ++y) {
                    const std::vector<uint16_t> row = row_of(b, y);
                    pixels.insert(pixels.end(), row.begin(), row.end());
                }
            }
            return pixels;
        };
        std::vector<uint16_t> under_way;
        int left = 0, waited = 0;
        for (int i = 0; i < 600; ++i) {
            const int what = any(0, 30);
            if (what == 0) {
                look.wave = !look.wave;
            } else if (what == 1) {
                look.transmit = !look.transmit;
                look.source = look.transmit ? Source::Sent : Source::Radio;
            } else if (what < 5) {
                look.line_low_hz = any(0, 1) ? any(0, 1500) : -1;
                look.line_high_hz = any(0, 1) ? any(1500, 3500) : -1;
            } else if (what == 5 && i % 7 == 0) {
                look.high_hz = look.high_hz == 3600 ? 3000 : 3600;
            }
            const std::vector<int16_t> piece = sound.take(i % 97 ? kFrameSamples : View::kMaxSamplesPerTick);
            plain->tick(look, piece);
            rig->check_writes = i % 20 == 0;
            rig->tick(look, piece, left > 0);
            if (left > 0) {
                waited += rig->view->rows_waiting();
                TEST_ASSERT_TRUE_MESSAGE(under_way == read(), "drawn into what is being copied");
                --left;
            } else if (!rig->taken[static_cast<size_t>(Pane::kWaterfall)].empty()) {
                under_way = read();
                left = any(1, 3);
            }
        }
        TEST_ASSERT_GREATER_THAN(20, waited);
        rig->settle(look);
        plain->settle(look);
        TEST_ASSERT_TRUE(rig->shown == plain->shown);
    }
}

void only_what_changed_is_copied() {
    const Look look = {.line_low_hz = 300, .line_high_hz = 2700};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->settle(look);
    const auto copies = [&](Pane pane) { return rig->taken[static_cast<size_t>(pane)].size(); };
    for (int i = 0; i < 5; ++i) {
        rig->tick(look);
        TEST_ASSERT_EQUAL(0, copies(Pane::kCurve) + copies(Pane::kWaterfall));
    }
    rig->view->show_anew();  // As after LVGL drew over it
    rig->tick(look);
    TEST_ASSERT_EQUAL(1, copies(Pane::kCurve));
    TEST_ASSERT_EQUAL(1, copies(Pane::kWaterfall));
    // Moved lines of the filter change both
    const Look moved = {.line_low_hz = 500, .line_high_hz = 2700};
    rig->tick(moved);
    TEST_ASSERT_EQUAL(1, copies(Pane::kCurve));
    TEST_ASSERT_EQUAL(1, copies(Pane::kWaterfall));
    rig->tick(moved);
    TEST_ASSERT_EQUAL(0, copies(Pane::kCurve) + copies(Pane::kWaterfall));
}

int bar_for(int peak, int height) {
    return std::clamp((peak * height + 9830) / 19660, 2, height);  // 19660 is 0.6 of full scale
}

// The curve's rows show these peaks, the newest last: bars of 2 pixels and a gap on black, and nothing else
void check_curve_wave(const Rig &rig, const std::vector<int> &peaks) {
    const int width = rig.place.area.width;
    const int height = rig.place.curve_height;
    const int count = static_cast<int>(peaks.size());
    for (int x = 0; x < width; ++x) {
        const int back = (width - 1 - x) / 3;
        const bool bar = (width - 1 - x) % 3 != 0 && back < count;
        const int rows = bar ? bar_for(peaks[count - 1 - back], height) : 0;
        const int top = (height - rows) / 2;
        for (int y = 0; y < height; ++y) {
            TEST_ASSERT_EQUAL_HEX16(y >= top && y < top + rows ? kWaveColor : kBlack, rig.at(x, y));
        }
    }
}

// The pixels of some rows of the spectrum's area
std::vector<uint16_t> rows_of(const Rig &rig, int from, int to) {
    const Area &area = rig.place.area;
    return rig.pixels({.left = area.left, .top = area.top + from, .width = area.width, .height = to - from});
}

// Over the full width, 60 columns a second, the newest at the right, while the waterfall goes on below
void the_wave_in_the_curve_scrolls_above_the_waterfall() {
    for (const Place &place : {kSpectrum, kTall, place_of(1232, 116, 42), place_of(801, 150, 42),
                               place_of(1232, 290, 4)}) {
        const int curve = place.curve_height;
        const Look off = {.line_low_hz = 300, .line_high_hz = 2700, .pitch_hz = 700};
        Look on = off;
        on.wave = true;
        auto rig = std::make_unique<Rig>();
        auto plain = std::make_unique<Rig>();  // As it is without the wave
        rig->open(place);
        plain->open(place);
        rig->settle(off);
        plain->settle(off);
        rig->tick(on);
        check_curve_wave(*rig, {});
        std::vector<int> peaks;
        for (int i = 0; i < 500; ++i) {  // Two columns each, more than twice round
            std::vector<int16_t> piece(1600, 0);
            for (size_t column = 0; column < 2; ++column) {
                const int peak = static_cast<int>(((2 * i + column) * 331) % 24000);
                piece[800 * column + i % 800] = static_cast<int16_t>(i % 2 ? peak : -peak);
                peaks.push_back(peak);
            }
            rig->check_writes = i % 61 == 0;
            plain->check_writes = false;
            rig->tick(on, piece);
            plain->tick(off, piece);
            if (i % 23 == 0 || i == 499 || (i > 200 && i < 210)) {  // Also as the ring goes round
                check_curve_wave(*rig, peaks);
                TEST_ASSERT_TRUE(rows_of(*rig, curve, place.area.height) ==
                                 rows_of(*plain, curve, place.area.height));
            }
        }
        TEST_ASSERT_LESS_OR_EQUAL(4, rig->most_blits);
        // A second of sound is 60 columns
        rig->tick(off);
        rig->tick(on);
        check_curve_wave(*rig, {});  // Empty again
        for (int i = 0; i < 30; ++i) {
            rig->tick(on, std::vector<int16_t>(kInputHz / 30, 8000));
        }
        check_curve_wave(*rig, std::vector<int>(60, 8000));
    }
}

// From the first tick after the wave the curve is there, complete, with what is heard now
void the_curve_is_back_as_soon_as_the_wave_ends() {
    const Place place = place_of(1232, 196, 62);
    const Look receive = {.line_low_hz = 300, .line_high_hz = 2700};
    Look keying = receive;  // As in CW: the wave on transmit, the sound of the radio all the time
    keying.transmit = true;
    keying.wave = true;
    Sound quiet{.tones = {{900, 3000}}, .noise = 100};
    auto rig = std::make_unique<Rig>();
    auto plain = std::make_unique<Rig>();
    rig->open(place);
    plain->open(place);
    rig->settle(receive);
    plain->settle(receive);
    for (int i = 0; i < 30; ++i) {
        const std::vector<int16_t> piece = quiet.take(kTickSamples);
        rig->tick(receive, piece);
        plain->tick(receive, piece);
    }
    quiet.tones[0].hz = 1900;  // Heard only while the wave covers the curve
    Look plain_keying = keying;
    plain_keying.wave = false;
    for (int i = 0; i < 20; ++i) {
        const std::vector<int16_t> piece = quiet.take(kTickSamples);
        rig->tick(keying, piece);
        plain->tick(plain_keying, piece);
    }
    const std::vector<int16_t> piece = quiet.take(kTickSamples);
    rig->tick(receive, piece);
    plain->tick(receive, piece);
    TEST_ASSERT_GREATER_THAN(30, curve_height_at(*rig, static_cast<int>(column_of(kBelow, receive, 1900))));
    TEST_ASSERT_TRUE(rows_of(*rig, 0, kCurve) == rows_of(*plain, 0, kCurve));
}

// Every column of the curve's rows ends in the baseline or a line: it is the curve, all of it
void check_whole_curve(const Rig &rig) {
    for (int x = 0; x < rig.place.area.width; ++x) {
        const uint16_t pixel = rig.at(x, rig.place.curve_height - 1);
        TEST_ASSERT_TRUE(pixel == kRuleColor || pixel == kFilterColor || pixel == kTransmitFilterColor ||
                         pixel == kPitchColor);
    }
}

// Nothing of what the hidden curve held, after a long or a short transmission: not of what was sent, which stood high
// all over it, and not of what was received before
void the_curve_after_the_wave_shows_nothing_old() {
    const Look receive = {.line_low_hz = 300, .line_high_hz = 2700};
    Look transmit = receive;
    transmit.source = Source::Sent;
    transmit.transmit = true;
    transmit.wave = true;
    for (const Place &place : {kSpectrum, kTall}) {
        for (const int length : {1, 2, 5, 30}) {
            Sound radio{.tones = {{500, 12000}}, .noise = 2000};
            Sound microphone{.noise = 30};
            auto rig = std::make_unique<Rig>();
            rig->open(place);
            rig->settle(receive);
            play(*rig, transmit, microphone, 10);  // Its floor is that of a quiet room
            play(*rig, receive, radio, 30);
            TEST_ASSERT_GREATER_THAN(30, curve_height_at(*rig, static_cast<int>(column_of(kBelow, receive, 500))));
            microphone.noise = 8000;
            play(*rig, transmit, microphone, length);
            radio.tones[0].hz = 2400;
            const int heard = static_cast<int>(column_of(kBelow, receive, 2400));
            for (int i = 0; i < 30; ++i) {
                rig->tick(receive, radio.take(kTickSamples));
                check_whole_curve(*rig);
                for (int x = 0; x < kBelow.width; ++x) {
                    if (std::abs(x - heard) > 50) {
                        TEST_ASSERT_LESS_THAN(30, curve_height_at(*rig, x));
                    }
                }
            }
            TEST_ASSERT_GREATER_THAN(30, curve_height_at(*rig, heard));
        }
    }
}

// No work goes into the curve under the waveform of what is sent. It is all there with what is sent now when the
// waveform goes. In CW the sound stays that of the radio, and the curve goes on under the waveform
void the_curve_under_the_sent_wave_rests() {
    Look sent = {.line_low_hz = 300, .line_high_hz = 2700};
    sent.source = Source::Sent;
    sent.transmit = true;
    Look covered = sent;
    covered.wave = true;
    Sound voice{.tones = {{900, 3000}}, .noise = 100};
    auto rig = std::make_unique<Rig>();
    auto plain = std::make_unique<Rig>();  // As it is without the wave
    rig->open(kSpectrum);
    plain->open(kSpectrum);
    rig->settle(sent);
    plain->settle(sent);
    const auto both = [&](const Look &look, const Look &without, int ticks) {
        for (int i = 0; i < ticks; ++i) {
            const std::vector<int16_t> piece = voice.take(kTickSamples);
            rig->tick(look, piece);
            plain->tick(without, piece);
        }
    };
    both(sent, sent, 30);
    both(covered, sent, 10);  // The waveform comes, and its black
    const std::vector<uint16_t> resting = rig->curve.all;
    voice.tones[0].hz = 1900;
    both(covered, sent, 20);
    TEST_ASSERT_TRUE(rig->curve.all == resting);

    Look after = sent;
    after.pitch_hz = 700;  // A change for both, so that both draw at once
    both(after, after, 1);
    TEST_ASSERT_GREATER_THAN(30, curve_height_at(*rig, static_cast<int>(column_of(kBelow, after, 1900))));
    check_whole_curve(*rig);
    TEST_ASSERT_TRUE(rows_of(*rig, 0, kCurve) == rows_of(*plain, 0, kCurve));

    Look keying = after;
    keying.source = Source::Radio;
    keying.wave = true;
    play(*rig, keying, voice, 10);
    const std::vector<uint16_t> under = rig->curve.all;
    voice.tones[0].hz = 900;
    play(*rig, keying, voice, 10);
    TEST_ASSERT_FALSE(rig->curve.all == under);
}

void switching_the_wave_at_every_tick() {
    for (const Place &place : {place_of(1232, 196, 42), kSpectrum, kTall}) {
        const int curve = place.curve_height;
        Sound sound{.tones = {{700, 12000}, {2100, 6000}}, .noise = 1500};
        auto rig = std::make_unique<Rig>();
        rig->open(place);
        Look look = {.line_low_hz = 300, .line_high_hz = 2700, .pitch_hz = 700};
        for (int i = 0; i < 200; ++i) {
            look.wave = i % 2 == 0;
            if (i >= 60) {
                look.transmit = i % 4 < 2;
                look.source = i % 8 < 4 ? Source::Sent : Source::Radio;
            }
            rig->tick(look, sound.take(i % 3 ? kTickSamples : View::kMaxSamplesPerTick));
            if (i > 80 && !look.wave) {
                check_whole_curve(*rig);
            }
            if (i > 80 && look.wave) {
                TEST_ASSERT_EQUAL_HEX16(kBlack, rig->at(0, 0));  // Empty again each time
                TEST_ASSERT_EQUAL_HEX16(kBlack, rig->at(100, curve - 1));
            }
        }
        TEST_ASSERT_LESS_OR_EQUAL(4, rig->most_blits);
    }
}

void places_that_do_not_fit_are_refused() {
    auto rig = std::make_unique<Rig>();
    for (const Place &place : {place_of(1233, 100, 40), place_of(100, View::kMaxHeight + 1, 40), place_of(8, 100, 40),
                               Place{}, place_of(100, 60, 61), place_of(100, 100, -1),
                               place_of(100, 200, View::kMaxCurveHeight + 1)}) {
        TEST_ASSERT_FALSE(rig->view->open(place));
        rig->view->begin({.wave = true});
        rig->view->feed(std::vector<int16_t>(View::kMaxSamplesPerTick, 1000));
        rig->view->finish();
        TEST_ASSERT_EQUAL(0, rig->blits().size());
        TEST_ASSERT_EQUAL(0, rig->view->written());
    }
}

// The low-pass in front of the FFT: flat up to what is shown, and what folds into it is gone
void the_decimator_lets_no_aliases_through() {
    Decimator decimator;
    decimator.init();
    const auto response_db = [&](double hz) {
        decimator.restart();
        Sound sound{.tones = {{hz, 20000}}, .noise = 0};
        double sum = 0;
        size_t count = 0;
        std::array<int16_t, 128> out;
        for (int i = 0; i < 40; ++i) {
            const std::vector<int16_t> in = sound.take(512);
            const size_t made = decimator.process(in, out.data());
            for (size_t k = 0; k < made && i > 0; ++k, ++count) {
                sum += static_cast<double>(out[k]) * out[k];
            }
        }
        return 10 * std::log10(sum / count / (20000.0 * 20000.0 / 2) + 1e-12);
    };
    for (double hz = 100; hz <= 4800; hz += 97) {
        TEST_ASSERT_DOUBLE_WITHIN(1.0, 0.0, response_db(hz));
    }
    TEST_ASSERT_DOUBLE_WITHIN(1.0, 0.0, response_db(4800));
    for (double hz = 7000; hz < 24000; hz += 131) {
        TEST_ASSERT_LESS_THAN_DOUBLE(-40.0, response_db(hz));
    }
}

// The column nearest to hz, as an edge of the listening filter lies
int heard_column(const Area &area, const Look &look, int hz) {
    return std::clamp(static_cast<int>(std::lround(column_of(area, look, hz))), 0, area.width - 1);
}

// The curve of a picture without a listening filter, in the colors of one with it: the columns from first to before
// end are heard, the others not. The lines keep their colors, and the waterfall is the same
void check_heard(const Rig &rig, const Rig &plain, int first, int end) {
    const Area &area = rig.place.area;
    for (int y = 0; y < rig.place.curve_height; ++y) {
        for (int x = 0; x < area.width; ++x) {
            uint16_t want = plain.at(x, y);
            if (x >= first && x < end) {
                want = want == kBlack ? kHeardFieldColor : want;
            } else {
                want = want == kCurveColor ? kUnheardCurveColor : want == kFillColor ? kUnheardFillColor : want;
            }
            if (rig.at(x, y) != want) {
                char message[80];
                std::snprintf(message, sizeof(message), "at %d, %d, heard from %d to before %d", x, y, first, end);
                TEST_ASSERT_EQUAL_HEX16_MESSAGE(want, rig.at(x, y), message);
            }
        }
    }
    TEST_ASSERT_TRUE(rows_of(rig, rig.place.curve_height, area.height) ==
                     rows_of(plain, rig.place.curve_height, area.height));
}

// Two pictures of the same sound, one of them with a listening filter
struct Pair {
    std::unique_ptr<Rig> rig = std::make_unique<Rig>(), plain = std::make_unique<Rig>();
    Sound sound{.tones = {{450, 3000}, {700, 6000}, {900, 1500}}, .noise = 400};

    Pair(const Place &place, const Look &look) {
        rig->check_writes = plain->check_writes = false;
        rig->open(place);
        plain->open(place);
        rig->settle(without(look));
        plain->settle(without(look));
    }
    static Look without(Look look) {
        look.heard_low_hz = look.heard_high_hz = -1;
        return look;
    }
    void play(const Look &look, int ticks) {
        for (int i = 0; i < ticks; ++i) {
            const std::vector<int16_t> piece = sound.take(kTickSamples);
            rig->tick(look, piece);
            plain->tick(without(look), piece);
        }
    }
    // Until the curve of both is whole and as new as the sound
    void rest(const Look &look) {
        for (int i = 0; i < 10; ++i) {
            rig->tick(look);
            plain->tick(without(look));
        }
    }
};

const Look kListening = {.low_hz = 100, .high_hz = 2600, .line_low_hz = 300, .line_high_hz = 2400, .pitch_hz = 700,
                         .heard_low_hz = 575, .heard_high_hz = 825};

void the_curve_is_blue_inside_the_listening_filter_and_gray_beside_it() {
    for (const Place &place : {kSpectrum, kLarge, place_of(801, 150, 42)}) {
        Look look = kListening;
        Pair pair(place, look);
        const auto check = [&](int low, int high) {
            look.heard_low_hz = low;
            look.heard_high_hz = high;
            pair.play(look, 20);
            pair.rest(look);
            check_heard(*pair.rig, *pair.plain, heard_column(place.area, look, low),
                        heard_column(place.area, look, high) + 1);
        };
        // The pitch inside, both lines of the radio's filter beside
        check(575, 825);
        // The pitch and a line on gray columns
        check(1000, 2000);
        TEST_ASSERT_EQUAL_HEX16(kPitchColor, pair.rig->at(heard_column(place.area, look, 700), 0));
        // A line inside
        check(200, 500);
        // The lines go from gray and blue columns, and leave the side's colors
        look.line_low_hz = look.line_high_hz = look.pitch_hz = -1;
        check(575, 825);
    }
}

void a_listening_edge_outside_the_scale_is_at_its_end() {
    struct Case {
        int low, high;
        bool none;  // Nothing of the range is on the scale
    };
    const Case cases[] = {{50, 5000, false},   {100, 2600, false}, {50, 825, false},   {575, 5000, false},
                          {2600, 3000, false}, {50, 100, false},   {2700, 3000, true}, {50, 90, true}};
    Look look = kListening;
    Pair pair(kSpectrum, look);
    pair.play(look, 20);
    for (const Case &c : cases) {
        look.heard_low_hz = c.low;
        look.heard_high_hz = c.high;
        pair.rest(look);
        const int first = c.none ? 0 : heard_column(kBelow, look, c.low);
        const int end = c.none ? 0 : heard_column(kBelow, look, c.high) + 1;
        check_heard(*pair.rig, *pair.plain, first, end);
    }
}

// The pictures without a listening filter are what they were before there was one
constexpr uint32_t kCurveWithoutListening = 0xf85984fb;

void without_a_listening_filter_the_curve_is_as_before() {
    Look look = {.low_hz = 100, .high_hz = 2600, .line_low_hz = 300, .line_high_hz = 2400, .pitch_hz = 700};
    Sound sound{.tones = {{450, 3000}, {700, 6000}, {900, 1500}}, .noise = 400};
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    rig->open(kSpectrum);
    rig->settle(look);
    uint32_t hash = 2166136261u;
    for (int i = 0; i < 120; ++i) {
        look.line_high_hz = i >= 40 && i < 80 ? 2400 - 5 * (i - 40) : -1;
        look.transmit = i >= 90 && i < 100;
        rig->view->show_anew();  // So that the curve is drawn at every tick, however often it would be by itself
        rig->tick(look, sound.take(kFrameSamples));
        for (int y = 0; y < kBelow.height; ++y) {
            for (int x = 0; x < kBelow.width; ++x) {
                hash = (hash ^ rig->at(x, y)) * 16777619u;
            }
        }
    }
    TEST_ASSERT_EQUAL_HEX32(kCurveWithoutListening, hash);
}

void a_moved_listening_edge_redraws_only_the_columns_between() {
    Look look = kListening;
    look.tuning = {.averaging = 2, .flatten = true};
    look.passband_low_hz = 100;
    look.passband_high_hz = 2600;
    Pair pair(kLarge, look);
    pair.play(look, 60);
    pair.rest(look);
    Rig &rig = *pair.rig;
    const int width = kLarge.area.width;
    const std::array<std::array<int, 2>, 6> edges = {
        {{575, 845}, {575, 825}, {300, 825}, {1200, 1500}, {50, 5000}, {575, 825}}};
    for (const auto &[low, high] : edges) {
        const int old_first = heard_column(kLarge.area, look, look.heard_low_hz);
        const int old_end = heard_column(kLarge.area, look, look.heard_high_hz) + 1;
        look.heard_low_hz = low;
        look.heard_high_hz = high;
        const int first = heard_column(kLarge.area, look, low);
        const int end = heard_column(kLarge.area, look, high) + 1;
        const std::vector<uint16_t> curve = rig.curve.all, ring = rig.ring.all, background = rig.background.all;
        // A column that changes its side, and no other one
        const auto changes = [&](int x) { return (x >= old_first && x < old_end) != (x >= first && x < end); };
        int columns = 0;
        for (int x = 0; x < width; ++x) {
            columns += changes(x);
        }
        TEST_ASSERT_GREATER_THAN(0, columns);
        size_t written = 0;
        int ticks = 0;
        do {  // All of it may be more than a tick can write
            rig.check_writes = true;
            rig.tick(look);
            rig.check_writes = false;
            written += rig.view->written();
            ++ticks;
            TEST_ASSERT_TRUE(rig.taken[static_cast<size_t>(Pane::kWaterfall)].empty());
        } while (rig.view->written() != 0);
        TEST_ASSERT_LESS_OR_EQUAL(size_t(columns) * kLarge.curve_height * sizeof(uint16_t), written);
        if (columns < 100) {
            TEST_ASSERT_EQUAL(2, ticks);  // At once
        }
        TEST_ASSERT_TRUE(rig.ring.all == ring);
        TEST_ASSERT_TRUE(rig.background.all == background);
        for (size_t i = 0; i < curve.size(); ++i) {
            if (rig.curve.all[i] != curve[i]) {
                TEST_ASSERT_TRUE(changes(static_cast<int>((i - kGuard) % width)));
            }
        }
        pair.plain->settle(Pair::without(look));
        check_heard(rig, *pair.plain, first, end);
    }
}

// The edges follow the knob while the sound goes on: the waterfall is neither emptied nor learned again, and after the
// filter is off nothing of it stays
void the_waterfall_knows_nothing_of_the_listening_filter() {
    Look look = kListening;
    look.tuning = {.averaging = 2, .flatten = true};
    look.passband_low_hz = 100;
    look.passband_high_hz = 2600;
    Pair pair(kLarge, look);
    for (int i = 0; i < 200; ++i) {
        look.heard_low_hz = i % 30 < 20 ? 575 + 10 * (i % 11) : -1;
        look.heard_high_hz = i % 30 < 20 ? 825 + 25 * (i % 7) : -1;
        pair.play(look, 1);
        TEST_ASSERT_TRUE(rows_of(*pair.rig, kLarge.curve_height, kLarge.area.height) ==
                         rows_of(*pair.plain, kLarge.curve_height, kLarge.area.height));
    }
    look = Pair::without(look);
    pair.play(look, 10);
    pair.rest(look);
    TEST_ASSERT_TRUE(pair.rig->pixels(kLarge.area) == pair.plain->pixels(kLarge.area));
}

// The microphone is not filtered
void with_the_sent_sound_no_column_is_gray() {
    for (const bool wave : {false, true}) {
        Look receive = kListening;
        Pair pair(kSpectrum, receive);
        pair.play(receive, 20);
        Look transmit = receive;
        transmit.source = Source::Sent;
        transmit.transmit = true;
        transmit.wave = wave;
        const auto of_the_filter = [&] {
            const std::vector<uint16_t> curve = rows_of(*pair.rig, 0, kCurve);
            return std::count(curve.begin(), curve.end(), kUnheardCurveColor) +
                   std::count(curve.begin(), curve.end(), kUnheardFillColor) +
                   std::count(curve.begin(), curve.end(), kHeardFieldColor);
        };
        TEST_ASSERT_GREATER_THAN(0, of_the_filter());
        pair.play(transmit, 2);  // All of the curve may be more than a tick can write
        for (int i = 0; i < 20; ++i) {
            pair.play(transmit, 1);
            TEST_ASSERT_EQUAL(0, of_the_filter());
        }
        pair.rest(transmit);
        TEST_ASSERT_TRUE(pair.rig->pixels(kBelow) == pair.plain->pixels(kBelow));
        pair.play(receive, 20);
        pair.rest(receive);
        check_heard(*pair.rig, *pair.plain, heard_column(kBelow, receive, 575),
                    heard_column(kBelow, receive, 825) + 1);
    }
}

// In CW the radio's sound is shown on transmit too. With fast break-in the key would else color the curve anew each time
void keying_does_not_change_what_is_gray() {
    Look look = kListening;
    Pair pair(kSpectrum, look);
    pair.play(look, 20);
    for (int i = 0; i < 40; ++i) {
        look.transmit = i / 4 % 2 == 0;
        pair.play(look, 1);
        const std::vector<uint16_t> curve = rows_of(*pair.rig, 0, kCurve);
        TEST_ASSERT_GREATER_THAN(0, std::count(curve.begin(), curve.end(), kUnheardCurveColor));
    }
    pair.rest(look);
    check_heard(*pair.rig, *pair.plain, heard_column(kBelow, look, 575), heard_column(kBelow, look, 825) + 1);
}

// Switching the filter on or off changes most of the curve, which takes several ticks, none above what it may write
void a_listening_filter_switched_on_is_soon_all_there() {
    for (const Place &place : {kSpectrum, kLarge}) {
        Look look = kListening;
        Pair pair(place, look);
        pair.play(look, 30);
        for (const Look &next : {Pair::without(look), look}) {
            pair.rest(next);
            const std::vector<uint16_t> whole = pair.rig->pixels(place.area);
            Look other = next.heard_low_hz < 0 ? look : Pair::without(look);
            pair.rest(other);
            pair.rig->check_writes = true;
            for (int i = 0; i < 8; ++i) {
                pair.rig->tick(next);
            }
            pair.rig->check_writes = false;
            TEST_ASSERT_TRUE(pair.rig->pixels(place.area) == whole);
        }
    }
}

// Rows of pixels, what is not of the picture in gray
// The picture turned round, left to right
std::vector<uint16_t> turned(std::vector<uint16_t> pixels, int width) {
    for (auto row = pixels.begin(); row != pixels.end(); row += width) {
        std::reverse(row, row + width);
    }
    return pixels;
}

// The lower sideband, whose 0 Hz side is at the right: the same picture turned round, of the same sound
void the_lower_sideband_is_the_mirror_image() {
    const Look looks[] = {{.low_hz = 100, .high_hz = 2900},
                          {.low_hz = 450, .high_hz = 950, .passband_low_hz = 450, .passband_high_hz = 950}};  // Finer bins
    for (const Place &place : {kSpectrum, kLarge, place_of(801, 150, 42)}) {
        for (const Look &usual : looks) {
            Look mirrored = usual;
            mirrored.mirrored = true;
            auto one = std::make_unique<Rig>(), other = std::make_unique<Rig>();
            one->check_writes = other->check_writes = false;
            Sound sound{.tones = {{600, 6000}, {850, 1000}}, .noise = 300};
            one->open(place);
            other->open(place);
            one->settle(usual);
            other->settle(mirrored);
            for (int i = 0; i < 40; ++i) {
                const std::vector<int16_t> piece = sound.take(kTickSamples);
                one->tick(usual, piece);
                other->tick(mirrored, piece);
            }
            const int width = place.area.width, curve = place.curve_height;
            const Area below = {.left = place.area.left, .top = place.area.top + curve, .width = width,
                                .height = place.area.height - curve};
            TEST_ASSERT_TRUE(other->pixels(below) == turned(one->pixels(below), width));
            // The line of the curve reaches to its left neighbor, which is the right one of the usual picture
            for (int x = 0; x + 1 < width; ++x) {
                TEST_ASSERT_EQUAL(curve_height_at(*one, x + 1), curve_height_at(*other, width - 1 - x));
            }
            // The loudest tone, in the curve and in the waterfall
            const double want = width - 1 - column_of(place.area, usual, 600);
            const double tolerance = 1.0 * kRateHz / kFftPoints * (width - 1) / (usual.high_hz - usual.low_hz) + 2;
            TEST_ASSERT_DOUBLE_WITHIN(tolerance, want,
                                      peak_column(width, [&](int x) { return brightness(other->at(x, curve)); }));
            TEST_ASSERT_DOUBLE_WITHIN(tolerance, want,
                                      peak_column(width, [&](int x) { return curve_height_at(*other, x); }));
        }
    }
}

// Without sound: the baseline, the filter's lines, the pitch line and the field of what is heard
void the_lines_and_what_is_heard_are_mirrored() {
    for (const Place &place : {kSpectrum, place_of(801, 150, 42)}) {
        for (const auto &[low, high] : {std::pair{575, 825}, std::pair{200, 500}, std::pair{50, 825}}) {
            Look usual = kListening;
            usual.heard_low_hz = low;
            usual.heard_high_hz = high;
            Look mirrored = usual;
            mirrored.mirrored = true;
            auto one = std::make_unique<Rig>(), other = std::make_unique<Rig>();
            one->open(place);
            other->open(place);
            one->settle(usual);
            other->settle(mirrored);
            TEST_ASSERT_TRUE(other->pixels(place.area) == turned(one->pixels(place.area), place.area.width));
            const int heard = place.area.width - 1 - heard_column(place.area, usual, low);
            TEST_ASSERT_EQUAL_HEX16(kHeardFieldColor, other->at(heard, place.curve_height / 2));
        }
    }
}

// No row of the one sideband stays in the picture of the other
void a_change_of_sideband_starts_an_empty_waterfall() {
    Look look = {.low_hz = 0, .high_hz = 3600};
    Sound sound{.tones = {{800, 8000}}, .noise = 2000};
    auto rig = std::make_unique<Rig>();
    rig->open(kSpectrum);
    rig->settle(look);
    for (const bool mirrored : {true, false}) {
        play(*rig, look, sound, 150);
        look.mirrored = mirrored;
        rig->tick(look, sound.take(View::kMaxSamplesPerTick));
        for (int y = kCurve + 3; y < kBelow.height; ++y) {
            for (int x = 0; x < kBelow.width; ++x) {
                TEST_ASSERT_EQUAL_HEX16(kBlack, rig->at(x, y));
            }
        }
    }
}

void write_pixels(const std::string &path, const std::vector<uint16_t> &pixels, int width) {
    FILE *file = std::fopen(path.c_str(), "wb");
    TEST_ASSERT_NOT_NULL(file);
    std::fprintf(file, "P6\n%d %d\n255\n", width, static_cast<int>(pixels.size()) / width);
    for (uint16_t pixel : pixels) {
        pixel = pixel == kUnder ? kGap : pixel;
        const int r = pixel >> 11, g = (pixel >> 5) & 63, b = pixel & 31;
        const uint8_t rgb[] = {static_cast<uint8_t>(r << 3 | r >> 2), static_cast<uint8_t>(g << 2 | g >> 4),
                               static_cast<uint8_t>(b << 3 | b >> 2)};
        std::fwrite(rgb, 1, sizeof(rgb), file);
    }
    std::fclose(file);
}
// A part of the screen
void write_ppm(const std::string &path, const Rig &rig, const Area &area) {
    write_pixels(path, rig.pixels(area), area.width);
}
// Harmonics of a voice whose pitch and formants move, in syllables, over the noise of an SSB filter
std::vector<int16_t> speech(size_t at, size_t count, std::mt19937 &random) {
    std::normal_distribution<double> hiss(0, 1);
    static double phase = 0;
    static double low = 0;
    std::vector<int16_t> out(count);
    for (size_t i = 0; i < count; ++i) {
        const double t = static_cast<double>(at + i) / kInputHz;
        const double pitch = 130 + 25 * std::sin(2 * kPi * 1.3 * t);
        phase += 2 * kPi * pitch / kInputHz;
        const double f1 = 500 + 250 * std::sin(2 * kPi * 2.1 * t);
        const double f2 = 1500 + 600 * std::sin(2 * kPi * 1.7 * t + 1);
        const double syllable = std::max(0.0, std::sin(2 * kPi * 2.5 * t));
        double sum = 0;
        for (int h = 2; h * pitch < 3000; ++h) {
            const double f = h * pitch;
            const auto formant = [f](double center, double width) {
                return std::exp(-std::pow((f - center) / width, 2));
            };
            sum += (formant(f1, 250) + 0.4 * formant(f2, 300) + 0.15 * formant(2500, 300) + 0.02) * std::sin(h * phase);
        }
        low += 0.25 * (hiss(random) - low);
        out[i] = static_cast<int16_t>(std::clamp(5000 * syllable * sum + 250 * low, -32767.0, 32767.0));
    }
    return out;
}

void write_pictures(const std::string &folder) {
    auto rig = std::make_unique<Rig>();
    rig->check_writes = false;
    std::mt19937 random(3);
    size_t at = 0;
    const auto talk = [&](const Look &look, int ticks) {
        for (int i = 0; i < ticks; ++i, at += kTickSamples) {
            rig->tick(look, speech(at, kTickSamples, random));
        }
    };

    const Look voice = {.low_hz = 0, .high_hz = 3600, .line_low_hz = 200, .line_high_hz = 2800};
    rig->open(kSpectrum);
    rig->settle(voice);
    talk(voice, 140);
    write_ppm(folder + "/spectrum_voice.ppm", *rig, kBelow);

    const Look cw = {.low_hz = 400, .high_hz = 1000, .line_low_hz = 450, .line_high_hz = 950, .pitch_hz = 700};
    rig->open(kSpectrum);
    rig->settle(cw);
    Sound keyed{.tones = {{700, 0}, {560, 0}, {840, 0}}, .noise = 400};
    for (int i = 0; i < 140; ++i) {
        keyed.tones[0].amplitude = (i / 3) % 4 != 3 ? 6000 : 0;
        keyed.tones[1].amplitude = (i / 7) % 2 == 0 ? 1500 : 0;
        keyed.tones[2].amplitude = (i / 11) % 3 != 0 ? 500 : 0;
        rig->tick(cw, keyed.take(kTickSamples));
    }
    write_ppm(folder + "/spectrum_cw.ppm", *rig, kBelow);

    // Receive, transmit with the waveform, receive, one below the other. Before PTT opens the microphone: silence
    const std::vector<int16_t> silence(kTickSamples, 0);
    Look on_air = voice;
    on_air.source = Source::Sent;
    on_air.transmit = true;
    on_air.wave = true;
    std::vector<uint16_t> three;
    const auto take = [&] {
        three.insert(three.end(), 8 * kBelow.width, kGap);
        const std::vector<uint16_t> now = rig->pixels(kBelow);
        three.insert(three.end(), now.begin(), now.end());
    };
    rig->open(kSpectrum);
    rig->settle(voice);
    talk(voice, 140);
    take();
    for (int i = 0; i < 6; ++i) {
        rig->tick(on_air, silence);
    }
    talk(on_air, 110);
    take();
    talk(voice, 40);
    take();
    write_pixels(folder + "/wide_wave.ppm", three, kBelow.width);
}

}  // namespace

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(a_sine_appears_at_its_column_on_each_scale);
    RUN_TEST(curve_and_waterfall_agree);
    RUN_TEST(filter_and_pitch_lines_are_where_they_belong);
    RUN_TEST(the_lines_of_a_changing_filter_leave_nothing_behind);
    RUN_TEST(nothing_but_the_baseline_and_lines_without_sound);
    RUN_TEST(another_scale_starts_an_empty_waterfall);
    RUN_TEST(the_classic_colors_show_the_noise_dark_blue_and_leave_the_curve);
    RUN_TEST(a_change_of_colors_starts_an_empty_waterfall);
    RUN_TEST(the_lower_sideband_is_the_mirror_image);
    RUN_TEST(the_lines_and_what_is_heard_are_mirrored);
    RUN_TEST(a_change_of_sideband_starts_an_empty_waterfall);
    RUN_TEST(a_narrow_filter_gets_the_finer_bins_until_it_is_well_wider);
    RUN_TEST(the_finer_bins_start_an_empty_waterfall);
    RUN_TEST(a_finer_waterfall_gets_as_many_rows);
    RUN_TEST(the_noise_of_a_finer_waterfall_is_as_dark);
    RUN_TEST(transmit_goes_on_in_the_same_waterfall_and_colors);
    RUN_TEST(a_change_of_source_starts_the_window_afresh);
    RUN_TEST(the_room_after_digital_silence_is_not_painted_white);
    RUN_TEST(each_source_keeps_its_own_noise_floor);
    RUN_TEST(a_change_over_stays_within_the_write_bound);
    RUN_TEST(the_tall_picture_is_complete_after_some_ticks);
    RUN_TEST(equal_to_a_complete_redraw);
    RUN_TEST(the_waterfall_gets_30_rows_a_second);
    RUN_TEST(the_curve_goes_with_the_rows);
    RUN_TEST(the_waveform_in_the_curve_is_copied_at_every_tick);
    RUN_TEST(what_must_be_seen_is_in_the_curve_at_once);
    RUN_TEST(the_curve_falls_as_soon_as_before);
    RUN_TEST(the_radios_af_gain_makes_the_noise_followed_fast);
    RUN_TEST(a_row_of_the_waterfall_is_the_peak_of_two_lines);
    RUN_TEST(fast_is_as_it_was_before_there_was_a_speed);
    RUN_TEST(a_slow_waterfall_gets_half_the_rows_and_copies);
    RUN_TEST(a_slow_row_is_the_peak_of_four_lines);
    RUN_TEST(the_noise_of_a_slow_waterfall_is_as_dark_as_that_of_a_fast_one);
    RUN_TEST(the_noise_of_a_long_waterfall_is_as_dark_as_that_of_a_fast_one);
    RUN_TEST(a_rapid_waterfall_gets_twice_the_rows_in_as_many_copies);
    RUN_TEST(a_rapid_waterfall_of_finer_bins_is_as_a_fast_one);
    RUN_TEST(the_noise_of_a_rapid_waterfall_is_as_dark_as_that_of_a_fast_one);
    RUN_TEST(a_rapid_waterfall_is_cleaned_too);
    RUN_TEST(a_long_waterfall_holds_over_a_minute);
    RUN_TEST(a_change_to_long_and_back_does_not_wait_for_rows);
    RUN_TEST(a_long_row_is_the_mean_of_its_power);
    RUN_TEST(a_long_waterfall_of_digital_silence_stays_black);
    RUN_TEST(a_change_of_speed_leaves_the_waterfall_and_the_noise_as_they_are);
    RUN_TEST(the_waterfall_is_as_it_was_with_the_curve_at_every_tick);
    RUN_TEST(nothing_is_drawn_into_what_a_copy_still_reads);
    RUN_TEST(the_largest_places_fit_and_a_row_more_does_not);
    RUN_TEST(a_full_waterfall_and_moving_lines_stay_within_what_a_tick_may_write);
    RUN_TEST(the_waterfall_lies_at_even_rows);
    RUN_TEST(covered_rows_are_left_alone_and_their_history_is_kept);
    RUN_TEST(covered_rows_change_while_a_copy_is_under_way);
    RUN_TEST(covered_rows_outside_the_area_are_clamped);
    RUN_TEST(only_what_changed_is_copied);
    RUN_TEST(the_wave_in_the_curve_scrolls_above_the_waterfall);
    RUN_TEST(the_curve_is_back_as_soon_as_the_wave_ends);
    RUN_TEST(the_curve_after_the_wave_shows_nothing_old);
    RUN_TEST(the_curve_under_the_sent_wave_rests);
    RUN_TEST(switching_the_wave_at_every_tick);
    RUN_TEST(places_that_do_not_fit_are_refused);
    RUN_TEST(the_curve_is_blue_inside_the_listening_filter_and_gray_beside_it);
    RUN_TEST(a_listening_edge_outside_the_scale_is_at_its_end);
    RUN_TEST(without_a_listening_filter_the_curve_is_as_before);
    RUN_TEST(a_moved_listening_edge_redraws_only_the_columns_between);
    RUN_TEST(the_waterfall_knows_nothing_of_the_listening_filter);
    RUN_TEST(with_the_sent_sound_no_column_is_gray);
    RUN_TEST(keying_does_not_change_what_is_gray);
    RUN_TEST(a_listening_filter_switched_on_is_soon_all_there);
    RUN_TEST(the_decimator_lets_no_aliases_through);
    if (argc > 1) {
        write_pictures(argv[1]);
    }
    return UNITY_END();
}
