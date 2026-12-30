// The pictures as the display would show them: the blits of View, put together on a screen. The buffers start out full
// of junk and lie between guards, and every tick is checked against the bound of what it may write.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <numbers>
#include <random>
#include <string>
#include <vector>

#include "scope_view.h"
#include "unity.h"

using namespace sound_scope;

void setUp() {}
void tearDown() {}

namespace {

constexpr double kPi = std::numbers::pi;
constexpr size_t kTickSamples = 1584;  // 33 ms
constexpr uint16_t kJunk = 0xdead;     // No colour of a picture
constexpr uint16_t kUnder = 0x0821;    // What LVGL has on the screen: no colour of a picture either
constexpr size_t kGuard = 4096;
constexpr int kScreenWidth = 1280, kScreenHeight = 720;
constexpr int kCurve = 62;
const Area kBelow = {.left = 24, .top = 424, .width = 1232, .height = 196};
const Area kAbove = {.left = 600, .top = 8, .width = 300, .height = 126};
const Places kSpectrum = {.spectrum = kBelow, .curve_height = kCurve, .wave = {}};
const Places kWave = {.spectrum = {}, .wave = kAbove};
const Places kBoth = {.spectrum = kBelow, .curve_height = kCurve, .wave = kAbove};

unsigned transforms = 0;

// A real FFT as dl_fft hands it out: packed, in int16 with an exponent
int transform(void *, int16_t *data, int exponent) {
    ++transforms;
    constexpr size_t n = kFftPoints;
    static std::array<double, n> re, im;
    for (size_t i = 0, j = 0; i < n; ++i) {
        re[j] = data[i];
        im[j] = 0;
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j |= bit;
    }
    for (size_t half = 1; half < n; half *= 2) {
        for (size_t at = 0; at < n; at += 2 * half) {
            for (size_t k = 0; k < half; ++k) {
                const double c = std::cos(kPi * k / half), s = -std::sin(kPi * k / half);
                const double tr = re[at + half + k] * c - im[at + half + k] * s;
                const double ti = re[at + half + k] * s + im[at + half + k] * c;
                re[at + half + k] = re[at + k] - tr;
                im[at + half + k] = im[at + k] - ti;
                re[at + k] += tr;
                im[at + k] += ti;
            }
        }
    }
    double largest = 1;
    for (size_t k = 0; k <= n / 2; ++k) {
        largest = std::max({largest, std::fabs(re[k]), std::fabs(im[k])});
    }
    int shift = 0;
    while (largest / std::ldexp(1.0, shift) > 32767) {
        ++shift;
    }
    const auto scaled = [shift](double v) { return static_cast<int16_t>(std::lround(std::ldexp(v, -shift))); };
    data[0] = scaled(re[0]);
    data[1] = scaled(re[n / 2]);
    for (size_t k = 1; k < n / 2; ++k) {
        data[2 * k] = scaled(re[k]);
        data[2 * k + 1] = scaled(im[k]);
    }
    return exponent + shift;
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

struct Rig {
    Buffer background{View::kBackgroundPixels};
    Buffer curve{View::kCurvePixels};
    Buffer ring{View::kRingPixels};
    Buffer wave{View::kWavePixels};
    alignas(16) std::array<int16_t, kFftPoints> fft{};
    std::unique_ptr<View> view = std::make_unique<View>();
    Places places{};
    std::vector<uint16_t> screen = std::vector<uint16_t>(size_t{kScreenWidth} * kScreenHeight, kUnder);
    size_t most_written = 0;
    size_t most_blits = 0;
    bool check_writes = true;

    Rig() { view->init({background.data(), curve.data(), ring.data(), wave.data(), fft.data()}, transform, nullptr); }

    std::array<Buffer *, 4> buffers() { return {&background, &curve, &ring, &wave}; }

    void open(const Places &with) {
        places = with;
        TEST_ASSERT_TRUE(view->open(places));
        std::fill(screen.begin(), screen.end(), kUnder);
    }

    void tick(const Look &look, std::span<const int16_t> sound = {}) {
        std::array<std::vector<uint16_t>, 4> before;
        if (check_writes) {
            for (size_t b = 0; b < before.size(); ++b) {
                before[b] = buffers()[b]->all;
            }
        }
        view->begin(look);
        for (size_t at = 0; at < sound.size(); at += 512) {
            view->feed(sound.subspan(at, std::min<size_t>(512, sound.size() - at)));
        }
        view->finish();
        TEST_ASSERT_LESS_OR_EQUAL(View::kWriteBytesPerTick, view->written());
        most_written = std::max(most_written, view->written());
        if (check_writes) {
            size_t changed = 0;
            for (size_t b = 0; b < before.size(); ++b) {
                const std::vector<uint16_t> &after = buffers()[b]->all;
                for (size_t i = 0; i < before[b].size(); ++i) {
                    changed += before[b][i] != after[i];
                }
            }
            TEST_ASSERT_LESS_OR_EQUAL(view->written(), changed * sizeof(uint16_t));
        }
        for (const Buffer *buffer : buffers()) {
            TEST_ASSERT_TRUE(buffer->guards_whole());
        }
        compose(look);
    }

    // As the copies would, checking that they stay inside the places, and cover each of them once or not at all
    void compose(const Look &look) {
        std::array<Blit, View::kMaxBlits> blits;
        const size_t count = view->blits(blits);
        most_blits = std::max(most_blits, count);
        std::vector<uint8_t> covered(screen.size(), 0);
        for (size_t i = 0; i < count; ++i) {
            const Blit &b = blits[i];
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
            TEST_ASSERT_TRUE(b.width > 0 && b.height > 0 && b.x >= 0 && b.y >= 0 && b.x + b.width <= b.stride &&
                             b.y + b.height <= b.rows);
            const auto inside = [&b](const Area &area) {
                return b.to_x >= area.left && b.to_y >= area.top && b.to_x + b.width <= area.left + area.width &&
                       b.to_y + b.height <= area.top + area.height;
            };
            TEST_ASSERT_TRUE(inside(places.spectrum) || (look.wave && inside(places.wave)));
            for (int y = 0; y < b.height; ++y) {
                for (int x = 0; x < b.width; ++x) {
                    const size_t to = static_cast<size_t>(b.to_y + y) * kScreenWidth + b.to_x + x;
                    const uint16_t pixel = b.picture[static_cast<size_t>(b.y + y) * b.stride + b.x + x];
                    TEST_ASSERT_TRUE(pixel != kJunk);
                    screen[to] = pixel;
                    ++covered[to];
                }
            }
        }
        for (const Area &area : {places.spectrum, places.wave}) {
            if (area.width == 0) {
                continue;
            }
            const uint8_t first = covered[static_cast<size_t>(area.top) * kScreenWidth + area.left];
            TEST_ASSERT_LESS_OR_EQUAL(1, first);
            for (int y = area.top; y < area.top + area.height; ++y) {
                for (int x = area.left; x < area.left + area.width; ++x) {
                    TEST_ASSERT_EQUAL(first, covered[static_cast<size_t>(y) * kScreenWidth + x]);
                }
            }
        }
    }

    // Long enough without sound for everything that was spread over ticks
    void settle(const Look &look) {
        for (int i = 0; i < 40; ++i) {
            tick(look);
        }
    }

    // In the spectrum's area, and in the wave's
    uint16_t at(int x, int y) const { return on_screen(places.spectrum, x, y); }
    uint16_t wave_at(int x, int y) const { return on_screen(places.wave, x, y); }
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
    for (int y = 0; y < kCurve - 1; ++y) {
        if (rig.at(x, y) == kCurveColor || rig.at(x, y) == kTransmitCurveColor) {
            return kCurve - 1 - y;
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
    const Area &area = rig.places.spectrum;
    const auto first = [&](int hz) {
        if (hz < look.low_hz || hz > look.high_hz) {
            return -10;
        }
        return std::clamp(static_cast<int>(std::lround(column_of(area, look, hz))) - 1, 0, area.width - 2);
    };
    const int low = first(look.filter_low_hz);
    const int high = first(look.filter_high_hz);
    const int pitch = first(look.pitch_hz);
    const auto on = [](int line, int x) { return x == line || x == line + 1; };
    const uint16_t filter = look.transmit ? kTransmitFilterColor : kFilterColor;
    for (int y = 0; y < area.height; ++y) {
        for (int x = 0; x < area.width; ++x) {
            const bool in_curve = y < rig.places.curve_height;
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
    for (Look look : {Look{.low_hz = 100, .high_hz = 2900, .filter_low_hz = 300, .filter_high_hz = 2700},
                      Look{.low_hz = 400, .high_hz = 1000, .filter_low_hz = 450, .filter_high_hz = 950, .pitch_hz = 700},
                      Look{.low_hz = 0, .high_hz = 5000, .filter_low_hz = 0, .filter_high_hz = 5000},
                      Look{.low_hz = 0, .high_hz = 3600, .filter_low_hz = 200, .filter_high_hz = 4000, .pitch_hz = 200}}) {
        rig->open(kSpectrum);
        rig->settle(look);
        check_lines(*rig, look);  // Without any sound
        play(*rig, look, sound, 8);
        check_lines(*rig, look);
        // Moved and taken away while the waterfall holds lines
        look.filter_low_hz += 30;
        look.filter_high_hz -= 100;
        look.pitch_hz = -1;
        play(*rig, look, sound, 8);
        rig->settle(look);
        check_lines(*rig, look);
        // Grey while transmitting, in every row of the waterfall at once, and back
        for (const bool transmit : {true, false}) {
            look.transmit = transmit;
            play(*rig, look, sound, 1);
            const uint16_t grey_or_not = transmit ? kTransmitFilterColor : kFilterColor;
            const int x = static_cast<int>(std::lround(column_of(kBelow, look, look.filter_low_hz)));
            for (int y = kCurve; y < kBelow.height; ++y) {
                const bool drawn = rig->at(std::max(x - 1, 0), y) == grey_or_not || rig->at(x, y) == grey_or_not;
                TEST_ASSERT_TRUE(drawn);
            }
            rig->settle(look);
            check_lines(*rig, look);
        }
        look.filter_low_hz = look.filter_high_hz = -1;
        rig->settle(look);
        check_lines(*rig, look);
    }
}

void nothing_but_the_baseline_and_lines_without_sound() {
    const Look look = {.low_hz = 100, .high_hz = 2900, .filter_low_hz = 300, .filter_high_hz = 2700};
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
    look = {.low_hz = 400, .high_hz = 1000, .filter_low_hz = 500, .filter_high_hz = 900, .pitch_hz = 700};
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

// How many pixels of a row of the waterfall, the filter's lines aside, lean to red, to blue or are bright
struct Row {
    int red = 0, blue = 0, lit = 0, bright = 0;
    double mean = 0;
};

Row row_of(const Rig &rig, int y) {
    Row row;
    const int width = rig.places.spectrum.width;
    for (int x = 0; x < width; ++x) {
        const uint16_t pixel = rig.at(x, y);
        if (pixel == kFilterColor || pixel == kTransmitFilterColor) {
            continue;
        }
        const int r = (pixel >> 11) * 2, b = (pixel & 31) * 2;
        row.red += r > b + 4;
        row.blue += b > r + 4;
        row.lit += pixel != kBlack;
        row.bright += brightness(pixel) > 100;
        row.mean += static_cast<double>(brightness(pixel)) / width;
    }
    return row;
}

// Of a waterfall without the filter's lines, to compare rows that moved down
std::vector<uint16_t> row_pixels(const Rig &rig, int y) {
    std::vector<uint16_t> out;
    for (int x = 0; x < rig.places.spectrum.width; ++x) {
        const uint16_t pixel = rig.at(x, y);
        out.push_back(pixel == kFilterColor || pixel == kTransmitFilterColor ? kBlack : pixel);
    }
    return out;
}

// Receive, transmit, receive: one waterfall, the lines keep their colours
void transmit_goes_on_in_red_in_the_same_waterfall() {
    Look receive = {.filter_low_hz = 300, .filter_high_hz = 2700};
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
    TEST_ASSERT_GREATER_THAN(10, row_of(*rig, kCurve).blue);

    // The first tick of the change-over: the old line is still at the top, or moved down by the new one
    rig->tick(transmit, microphone.take(kTickSamples));
    int moved = 0;
    while (moved < 3 && row_pixels(*rig, kCurve + moved) != last_received) {
        ++moved;
    }
    TEST_ASSERT_LESS_THAN(3, moved);
    play(*rig, transmit, microphone, 29);
    const Row sent = row_of(*rig, kCurve);
    TEST_ASSERT_GREATER_THAN(10, sent.red);
    TEST_ASSERT_EQUAL(0, sent.blue);
    TEST_ASSERT_GREATER_THAN(10, row_of(*rig, kCurve + 40).blue);  // What was received before it
    TEST_ASSERT_EQUAL(0, row_of(*rig, kCurve + 40).red);
    const auto count = [&](uint16_t color) {
        int n = 0;
        for (int y = 0; y < kCurve; ++y) {
            for (int x = 0; x < kBelow.width; ++x) {
                n += rig->at(x, y) == color;
            }
        }
        return n;
    };
    TEST_ASSERT_GREATER_THAN(100, count(kTransmitFillColor));
    TEST_ASSERT_GREATER_THAN(1000, count(kTransmitCurveColor));
    TEST_ASSERT_EQUAL(0, count(kFillColor) + count(kCurveColor));
    TEST_ASSERT_GREATER_THAN(1000, count(kRuleColor));
    check_lines(*rig, transmit);  // Grey

    play(*rig, receive, radio, 30);
    TEST_ASSERT_GREATER_THAN(10, row_of(*rig, kCurve).blue);
    TEST_ASSERT_GREATER_THAN(10, row_of(*rig, kCurve + 40).red);
    TEST_ASSERT_GREATER_THAN(10, row_of(*rig, kCurve + 70).blue);
    TEST_ASSERT_EQUAL(0, count(kTransmitFillColor) + count(kTransmitCurveColor));
    check_lines(*rig, receive);

    // As in CW: transmit with the radio's sound, which goes on without a new start
    Look sidetone = receive;
    sidetone.transmit = true;
    play(*rig, sidetone, radio, 10);
    TEST_ASSERT_GREATER_THAN(10, row_of(*rig, kCurve).red);
    TEST_ASSERT_EQUAL(0, row_of(*rig, kCurve).blue);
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

// Every tick of change-overs with all at once, the largest places and the most sound a tick takes
void a_change_over_stays_within_the_write_bound() {
    for (const int curve : {0, kCurve, 196}) {
        const Places places = {.spectrum = {.left = 24, .top = 424, .width = 1232, .height = 196},
                               .curve_height = curve,
                               .wave = {.left = 600, .top = 8, .width = 320, .height = 140}};
        Sound sound{.tones = {{700, 12000}, {2100, 6000}}, .noise = 1500};
        auto rig = std::make_unique<Rig>();
        rig->open(places);
        Look look = {.wave = true, .filter_low_hz = 300, .filter_high_hz = 2700, .pitch_hz = 700};
        for (int i = 0; i < 60; ++i) {
            rig->tick(look, sound.take(View::kMaxSamplesPerTick));
        }
        for (int i = 0; i < 24; ++i) {
            look.transmit = i % 2 == 0;
            look.source = i % 4 < 2 ? Source::Sent : Source::Radio;
            if (i % 3 == 0) {
                look.filter_low_hz += 40;
                look.filter_high_hz -= 40;
            }
            rig->tick(look, sound.take(View::kMaxSamplesPerTick));
        }
        TEST_ASSERT_LESS_OR_EQUAL(View::kWriteBytesPerTick, rig->most_written);
    }
}

// Random looks and places, then the same pixels as pictures that had only what they still hold
void equal_to_a_complete_redraw() {
    std::mt19937 random(7);
    const auto any = [&](int from, int to) { return std::uniform_int_distribution<int>(from, to)(random); };
    const Places places[] = {
        kBoth,
        {.spectrum = {.left = 0, .top = 0, .width = 1232, .height = 196}, .curve_height = 0, .wave = {}},
        {.spectrum = {.left = 10, .top = 200, .width = 801, .height = 150}, .curve_height = 150, .wave = kAbove},
        {.spectrum = {.left = 24, .top = 424, .width = 1001, .height = 116},
         .curve_height = 40,
         .wave = {.left = 0, .top = 0, .width = 317, .height = 133}}};
    const std::array<std::array<int, 2>, 3> scales = {{{0, 3600}, {400, 1000}, {0, 5000}}};
    auto changed = std::make_unique<Rig>();
    changed->check_writes = false;
    for (int round = 0; round < 8; ++round) {
        const Places &with = places[any(0, 3)];
        changed->open(with);
        Sound sound{.tones = {{600, 3000}, {1900, 1000}}, .noise = 200};
        Look look = {};
        using Ticks = std::vector<std::pair<Look, std::vector<int16_t>>>;
        Ticks spectrum, wave;  // What each picture still holds
        for (int step = 0; step < 40; ++step) {
            const Look old = look;
            const int what = any(0, 11);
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
                look.filter_low_hz = any(0, 1) ? any(0, 2000) : -1;
                look.filter_high_hz = any(0, 1) ? look.filter_low_hz + any(0, 1) * any(0, 2000) : -1;
                look.pitch_hz = any(0, 1) ? any(300, 1200) : -1;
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
        const std::vector<uint16_t> of_spectrum = replay(spectrum)->pixels(with.spectrum);
        TEST_ASSERT_EQUAL_HEX16_ARRAY(of_spectrum.data(), changed->pixels(with.spectrum).data(), of_spectrum.size());
        if (look.wave && with.wave.width != 0) {
            const std::vector<uint16_t> of_wave = replay(wave)->pixels(with.wave);
            TEST_ASSERT_EQUAL_HEX16_ARRAY(of_wave.data(), changed->pixels(with.wave).data(), of_wave.size());
        }
    }
}

int bar_for(int peak, int height) {
    return std::clamp(static_cast<int>(std::lround(peak * height / (0.6 * 32767))), 2, height);
}

// The wave's area with these peaks, the newest last: bars of 2 pixels and a gap, symmetrical, newest at the right
void check_wave(const Rig &rig, const std::vector<int> &peaks) {
    const Area &area = rig.places.wave;
    const int count = static_cast<int>(peaks.size());
    for (int x = 0; x < area.width; ++x) {
        const int back = (area.width - 1 - x) / 3;
        const bool bar = (area.width - 1 - x) % 3 != 0 && back < count;
        const int rows = bar ? bar_for(peaks[count - 1 - back], area.height) : 0;
        const int top = (area.height - rows) / 2;
        for (int y = 0; y < area.height; ++y) {
            TEST_ASSERT_EQUAL_HEX16(y >= top && y < top + rows ? kWaveColor : kPanelColor, rig.wave_at(x, y));
        }
    }
}

void a_wave_scrolls_in_from_the_right() {
    TEST_ASSERT_EQUAL_HEX16(0x10a3, kPanelColor);  // color::kPanel of the theme, read from the board's screen
    for (const Area &area : {kAbove, Area{.left = 0, .top = 0, .width = 320, .height = 140},
                             Area{.left = 960, .top = 0, .width = 317, .height = 127}}) {
        const Look look = {.wave = true};
        auto rig = std::make_unique<Rig>();
        rig->open({.spectrum = {}, .wave = area});
        transforms = 0;
        rig->settle(look);
        check_wave(*rig, {});
        std::vector<int> peaks;
        for (int i = 0; i < 260; ++i) {  // More than twice round
            const int peak = (i * 331) % 24000;
            std::vector<int16_t> column(1600, 0);
            column[i % 1600] = static_cast<int16_t>(i % 2 ? peak : -peak);
            peaks.push_back(peak);
            rig->check_writes = i % 37 == 0;
            rig->tick(look, column);
            if (i % 17 == 0 || i == 259) {
                check_wave(*rig, peaks);
            }
        }
        // Silence is a thin line in the middle, a loud sound fills the height
        rig->tick(look, std::vector<int16_t>(1600, 0));
        peaks.push_back(0);
        rig->tick(look, std::vector<int16_t>(1600, -32768));
        peaks.push_back(32768);
        check_wave(*rig, peaks);
        TEST_ASSERT_EQUAL(0, transforms);  // Without a spectrum in sight
        TEST_ASSERT_LESS_OR_EQUAL(2, rig->most_blits);
    }
}

// While Look.wave is false its place is LVGL's; each time it comes back it begins empty
void the_wave_is_there_only_when_asked_and_begins_empty() {
    const Look off = {};
    const Look on = {.wave = true};
    Sound sound{.tones = {{900, 8000}}, .noise = 3000};
    auto rig = std::make_unique<Rig>();
    rig->open(kBoth);
    for (int i = 0; i < 40; ++i) {
        rig->tick(off, sound.take(kTickSamples));
        for (int y = 0; y < kAbove.height; ++y) {
            TEST_ASSERT_EQUAL_HEX16(kUnder, rig->wave_at(kAbove.width - 2, y));
        }
    }
    for (int round = 0; round < 2; ++round) {
        // The first time ever, its empty picture takes three ticks to paint
        for (int i = 0; i < (round == 0 ? 3 : 1); ++i) {
            rig->tick(on);
        }
        check_wave(*rig, {});
        play(*rig, on, sound, 20);
        TEST_ASSERT_EQUAL_HEX16(kWaveColor, rig->wave_at(kAbove.width - 2, kAbove.height / 2));
        rig->tick(off, sound.take(kTickSamples));
        std::array<Blit, View::kMaxBlits> blits;
        const size_t count = rig->view->blits(blits);
        for (size_t i = 0; i < count; ++i) {
            TEST_ASSERT_GREATER_OR_EQUAL(kBelow.top, blits[i].to_y);
        }
    }
    // Out of sight with no look to say so
    play(*rig, on, sound, 20);
    rig->view->forget_wave();
    rig->tick(on);
    check_wave(*rig, {});
}

// Each picture is as it is alone
void both_together_are_as_each_alone() {
    Look look = {.wave = true, .filter_low_hz = 300, .filter_high_hz = 2700};
    Sound sound{.tones = {{900, 8000}}, .noise = 500};
    auto both = std::make_unique<Rig>();
    auto spectrum = std::make_unique<Rig>();
    auto wave = std::make_unique<Rig>();
    both->open(kBoth);
    spectrum->open(kSpectrum);
    wave->open(kWave);
    for (Rig *rig : {both.get(), spectrum.get(), wave.get()}) {
        rig->check_writes = false;
        rig->settle(look);
    }
    for (int i = 0; i < 90; ++i) {
        look.transmit = i >= 30 && i < 60;
        look.source = look.transmit ? Source::Sent : Source::Radio;
        const std::vector<int16_t> piece = sound.take(kTickSamples);
        for (Rig *rig : {both.get(), spectrum.get(), wave.get()}) {
            rig->tick(look, piece);
        }
    }
    for (Rig *rig : {both.get(), spectrum.get(), wave.get()}) {
        rig->settle(look);
    }
    TEST_ASSERT_TRUE(both->pixels(kBelow) == spectrum->pixels(kBelow));
    TEST_ASSERT_TRUE(both->pixels(kAbove) == wave->pixels(kAbove));
    TEST_ASSERT_EQUAL(5, both->most_blits);
}

void neither_shows_nothing() {
    Sound sound{.tones = {{900, 8000}}};
    auto rig = std::make_unique<Rig>();
    rig->open({});
    transforms = 0;
    play(*rig, {.wave = true}, sound, 20);
    TEST_ASSERT_EQUAL(0, rig->most_blits);
    TEST_ASSERT_EQUAL(0, rig->most_written);
    TEST_ASSERT_EQUAL(0, transforms);
}

void places_that_do_not_fit_are_refused() {
    auto rig = std::make_unique<Rig>();
    for (const Places &places : {Places{.spectrum = {.width = 1233, .height = 100}, .wave = {}},
                                 Places{.spectrum = {.width = 100, .height = 197}, .wave = {}},
                                 Places{.spectrum = {.width = 8, .height = 100}, .wave = {}},
                                 Places{.spectrum = {.width = 100, .height = 100}, .curve_height = 101, .wave = {}},
                                 Places{.spectrum = kBelow, .wave = {.width = 321, .height = 126}},
                                 Places{.spectrum = {}, .wave = {.width = 300, .height = 141}}}) {
        TEST_ASSERT_FALSE(rig->view->open(places));
        std::array<Blit, View::kMaxBlits> blits;
        rig->view->begin({.wave = true});
        rig->view->finish();
        TEST_ASSERT_EQUAL(0, rig->view->blits(blits));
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

// A part of the screen, what is not of a picture in the panel's colour
void write_ppm(const std::string &path, const Rig &rig, const Area &area) {
    FILE *file = std::fopen(path.c_str(), "wb");
    TEST_ASSERT_NOT_NULL(file);
    std::fprintf(file, "P6\n%d %d\n255\n", area.width, area.height);
    for (uint16_t pixel : rig.pixels(area)) {
        pixel = pixel == kUnder ? kPanelColor : pixel;
        const int r = pixel >> 11, g = (pixel >> 5) & 63, b = pixel & 31;
        const uint8_t rgb[] = {static_cast<uint8_t>(r << 3 | r >> 2), static_cast<uint8_t>(g << 2 | g >> 4),
                               static_cast<uint8_t>(b << 3 | b >> 2)};
        std::fwrite(rgb, 1, sizeof(rgb), file);
    }
    std::fclose(file);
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
            const auto formant = [f](double centre, double width) {
                return std::exp(-std::pow((f - centre) / width, 2));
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

    const Look voice = {.low_hz = 0, .high_hz = 3600, .filter_low_hz = 200, .filter_high_hz = 2800};
    rig->open(kSpectrum);
    rig->settle(voice);
    talk(voice, 140);
    write_ppm(folder + "/spectrum_voice.ppm", *rig, kBelow);

    const Look cw = {.low_hz = 400, .high_hz = 1000, .filter_low_hz = 450, .filter_high_hz = 950, .pitch_hz = 700};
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

    // Receive, transmit, receive, with the wave above. Before PTT opens the microphone and after it: digital silence
    Look receive = voice;
    receive.wave = true;
    Look transmit = receive;
    transmit.source = Source::Sent;
    transmit.transmit = true;
    const std::vector<int16_t> silence(kTickSamples, 0);
    rig->open(kBoth);
    rig->settle(receive);
    talk(receive, 45);
    for (int i = 0; i < 6; ++i) {
        rig->tick(transmit, silence);
    }
    talk(transmit, 40);
    write_ppm(folder + "/transmit.ppm", *rig, {.left = 0, .top = 0, .width = kScreenWidth, .height = 640});
    for (int i = 0; i < 4; ++i) {
        rig->tick(transmit, silence);
    }
    talk(receive, 35);
    write_ppm(folder + "/receive_transmit_receive.ppm", *rig, kBelow);
    write_ppm(folder + "/wave.ppm", *rig, kAbove);
}

}  // namespace

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(a_sine_appears_at_its_column_on_each_scale);
    RUN_TEST(curve_and_waterfall_agree);
    RUN_TEST(filter_and_pitch_lines_are_where_they_belong);
    RUN_TEST(nothing_but_the_baseline_and_lines_without_sound);
    RUN_TEST(another_scale_starts_an_empty_waterfall);
    RUN_TEST(transmit_goes_on_in_red_in_the_same_waterfall);
    RUN_TEST(a_change_of_source_starts_the_window_afresh);
    RUN_TEST(the_room_after_digital_silence_is_not_painted_white);
    RUN_TEST(each_source_keeps_its_own_noise_floor);
    RUN_TEST(a_change_over_stays_within_the_write_bound);
    RUN_TEST(equal_to_a_complete_redraw);
    RUN_TEST(a_wave_scrolls_in_from_the_right);
    RUN_TEST(the_wave_is_there_only_when_asked_and_begins_empty);
    RUN_TEST(both_together_are_as_each_alone);
    RUN_TEST(neither_shows_nothing);
    RUN_TEST(places_that_do_not_fit_are_refused);
    RUN_TEST(the_decimator_lets_no_aliases_through);
    if (argc > 1) {
        write_pictures(argv[1]);
    }
    return UNITY_END();
}
