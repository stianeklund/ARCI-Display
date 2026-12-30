// The picture as the display would show it: the blits of View, put together. The buffers start out full of junk and
// lie between guards, and every tick is checked against the bound of what it may write.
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
constexpr uint16_t kJunk = 0xdead;     // No colour of the picture
constexpr size_t kGuard = 4096;
const Area kNormal = {.left = 24, .top = 424, .width = 1232, .height = 196, .curve_height = 62};

// A real FFT as dl_fft hands it out: packed, in int16 with an exponent
int transform(void *, int16_t *data, int exponent) {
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
    alignas(16) std::array<int16_t, kFftPoints> fft{};
    std::unique_ptr<View> view = std::make_unique<View>();
    Area area{};
    std::vector<uint16_t> screen;  // The area only
    size_t most_written = 0;
    size_t most_blits = 0;
    bool check_writes = true;

    Rig() { view->init({background.data(), curve.data(), ring.data(), fft.data()}, transform, nullptr); }

    void open(const Area &with) {
        area = with;
        TEST_ASSERT_TRUE(view->open(area));
        screen.assign(static_cast<size_t>(area.width) * area.height, kBlack);
    }

    void tick(const Look &look, std::span<const int16_t> sound = {}) {
        std::array<std::vector<uint16_t>, 3> before;
        if (check_writes) {
            before = {background.all, curve.all, ring.all};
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
            const std::array<const std::vector<uint16_t> *, 3> after = {&background.all, &curve.all, &ring.all};
            for (size_t b = 0; b < 3; ++b) {
                for (size_t i = 0; i < before[b].size(); ++i) {
                    changed += before[b][i] != (*after[b])[i];
                }
            }
            TEST_ASSERT_LESS_OR_EQUAL(view->written(), changed * sizeof(uint16_t));
        }
        TEST_ASSERT_TRUE(background.guards_whole() && curve.guards_whole() && ring.guards_whole());
        compose();
    }

    // As the copies would, checking that they stay inside and together cover the area once
    void compose() {
        std::array<Blit, View::kMaxBlits> blits;
        const size_t count = view->blits(blits);
        most_blits = std::max(most_blits, count);
        if (count == 0) {
            return;
        }
        std::vector<uint8_t> covered(screen.size(), 0);
        for (size_t i = 0; i < count; ++i) {
            const Blit &b = blits[i];
            const Buffer &source = b.picture == background.data() ? background : b.picture == curve.data() ? curve : ring;
            TEST_ASSERT_TRUE(b.picture == background.data() || b.picture == curve.data() || b.picture == ring.data());
            TEST_ASSERT_LESS_OR_EQUAL(source.size, static_cast<size_t>(b.stride) * b.rows);
            TEST_ASSERT_TRUE(b.width > 0 && b.height > 0 && b.x >= 0 && b.y >= 0 && b.x + b.width <= b.stride &&
                             b.y + b.height <= b.rows);
            TEST_ASSERT_TRUE(b.to_x >= 0 && b.to_y >= 0 && b.to_x + b.width <= area.width &&
                             b.to_y + b.height <= area.height);
            for (int y = 0; y < b.height; ++y) {
                for (int x = 0; x < b.width; ++x) {
                    const size_t to = static_cast<size_t>(b.to_y + y) * area.width + b.to_x + x;
                    screen[to] = b.picture[static_cast<size_t>(b.y + y) * b.stride + b.x + x];
                    ++covered[to];
                }
            }
        }
        TEST_ASSERT_TRUE(std::all_of(covered.begin(), covered.end(), [](uint8_t n) { return n == 1; }));
        TEST_ASSERT_TRUE(std::find(screen.begin(), screen.end(), kJunk) == screen.end());
    }

    // Long enough without sound for everything that was spread over ticks
    void settle(const Look &look) {
        for (int i = 0; i < 40; ++i) {
            tick(look);
        }
    }

    uint16_t at(int x, int y) const { return screen[static_cast<size_t>(y) * area.width + x]; }
};

// Sines and noise, running on from one call to the next
struct Sound {
    struct Tone {
        double hz, amplitude;
    };
    std::vector<Tone> tones;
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
    for (int y = 0; y < rig.area.curve_height - 1; ++y) {
        if (rig.at(x, y) == kCurveColor) {
            return rig.area.curve_height - 1 - y;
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
        rig->open(kNormal);
        rig->settle(look);
        play(*rig, look, sound, 30);
        // Hann: a sine between two bins is as high in both, so within a bin
        const double tolerance = 1.0 * kRateHz / kFftPoints * (kNormal.width - 1) / (c.high - c.low) + 2;
        const double want = column_of(kNormal, look, c.hz);
        const double waterfall = peak_column(kNormal.width, [&](int x) { return brightness(rig->at(x, 62)); });
        const double curve = peak_column(kNormal.width, [&](int x) { return curve_height_at(*rig, x); });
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
    rig->open(kNormal);
    rig->settle(look);
    play(*rig, look, sound, 40);
    for (const Sound::Tone &tone : sound.tones) {
        const int x = static_cast<int>(std::lround(column_of(kNormal, look, tone.hz)));
        TEST_ASSERT_GREATER_THAN(40, curve_height_at(*rig, x));
        TEST_ASSERT_GREATER_THAN(100, brightness(rig->at(x, 62)));
    }
    for (const int hz : {200, 1000, 2000, 3300}) {
        const int x = static_cast<int>(std::lround(column_of(kNormal, look, hz)));
        TEST_ASSERT_LESS_THAN(15, curve_height_at(*rig, x));
        TEST_ASSERT_LESS_THAN(40, brightness(rig->at(x, 62)));
    }
}

void check_lines(const Rig &rig, const Look &look) {
    const auto first = [&](int hz) {
        if (hz < look.low_hz || hz > look.high_hz) {
            return -10;
        }
        return std::clamp(static_cast<int>(std::lround(column_of(rig.area, look, hz))) - 1, 0, rig.area.width - 2);
    };
    const int low = first(look.filter_low_hz);
    const int high = first(look.filter_high_hz);
    const int pitch = first(look.pitch_hz);
    const auto on = [](int line, int x) { return x == line || x == line + 1; };
    for (int y = 0; y < rig.area.height; ++y) {
        for (int x = 0; x < rig.area.width; ++x) {
            const bool in_curve = y < rig.area.curve_height;
            const uint16_t pixel = rig.at(x, y);
            if (in_curve && on(pitch, x)) {
                TEST_ASSERT_EQUAL_HEX16(kPitchColor, pixel);
            } else if (on(low, x) || on(high, x)) {
                TEST_ASSERT_EQUAL_HEX16(kFilterColor, pixel);
            } else {
                TEST_ASSERT_TRUE(pixel != kFilterColor && pixel != kPitchColor);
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
        rig->open(kNormal);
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
        look.filter_low_hz = look.filter_high_hz = -1;
        rig->settle(look);
        check_lines(*rig, look);
    }
}

void nothing_but_the_baseline_and_lines_without_sound() {
    const Look look = {.low_hz = 100, .high_hz = 2900, .filter_low_hz = 300, .filter_high_hz = 2700};
    auto rig = std::make_unique<Rig>();
    rig->open(kNormal);
    rig->settle(look);
    for (int y = 0; y < kNormal.height; ++y) {
        TEST_ASSERT_EQUAL_HEX16(y == kNormal.curve_height - 1 ? kRuleColor : kBlack, rig->at(10, y));
    }
}

// Another scale: none of the old lines stays, and a tick writes no more than it may, also after a pause
void another_scale_starts_an_empty_waterfall() {
    Look look = {.low_hz = 0, .high_hz = 3600};
    Sound sound{.tones = {{800, 8000}}, .noise = 2000};
    auto rig = std::make_unique<Rig>();
    rig->open(kNormal);
    rig->settle(look);
    play(*rig, look, sound, 150);
    look = {.low_hz = 400, .high_hz = 1000, .filter_low_hz = 500, .filter_high_hz = 900, .pitch_hz = 700};
    rig->tick(look, sound.take(View::kMaxSamplesPerTick));
    int lit = 0;
    for (int y = kNormal.curve_height + 3; y < kNormal.height; ++y) {
        lit += rig->at(100, y) != kBlack;
    }
    TEST_ASSERT_EQUAL(0, lit);
    for (int i = 0; i < 20; ++i) {
        rig->tick(look, sound.take(View::kMaxSamplesPerTick));
    }
    TEST_ASSERT_LESS_OR_EQUAL(View::kWriteBytesPerTick, rig->most_written);
    TEST_ASSERT_EQUAL(3, rig->most_blits);
}

// Random looks and areas, then the same pixels as a picture that had the last one from the start
void equal_to_a_complete_redraw() {
    std::mt19937 random(7);
    const auto any = [&](int from, int to) { return std::uniform_int_distribution<int>(from, to)(random); };
    const Area areas[] = {kNormal,
                          {.left = 0, .top = 0, .width = 1232, .height = 196, .curve_height = 0},
                          {.left = 10, .top = 10, .width = 801, .height = 150, .curve_height = 150},
                          {.left = 24, .top = 424, .width = 1001, .height = 116, .curve_height = 40}};
    const std::array<std::array<int, 2>, 3> scales = {{{0, 3600}, {400, 1000}, {0, 5000}}};
    auto changed = std::make_unique<Rig>();
    changed->check_writes = false;
    for (int round = 0; round < 8; ++round) {
        const Area area = areas[any(0, 3)];
        changed->open(area);
        Sound sound{.tones = {{600, 3000}, {1900, 1000}}, .noise = 200};
        Look look = {};
        std::vector<std::vector<int16_t>> since;  // What the picture holds: the sound since the last new start
        for (int step = 0; step < 40; ++step) {
            const Look old = look;
            const int what = any(0, 9);
            if (what == 0) {
                const auto &scale = scales[any(0, 2)];
                look.low_hz = scale[0];
                look.high_hz = scale[1];
            } else if (what == 1) {
                look.show = static_cast<Show>(any(0, 2));
            } else if (what < 6) {
                look.filter_low_hz = any(0, 1) ? any(0, 2000) : -1;
                look.filter_high_hz = any(0, 1) ? look.filter_low_hz + any(0, 1) * any(0, 2000) : -1;
                look.pitch_hz = any(0, 1) ? any(300, 1200) : -1;
            }
            if (look.show != old.show || (look.show == Show::Spectrum &&
                                          (look.low_hz != old.low_hz || look.high_hz != old.high_hz))) {
                since.clear();
            }
            sound.tones[0].amplitude = any(0, 20000);
            since.push_back(sound.take(any(0, 3) == 0 ? View::kMaxSamplesPerTick : kTickSamples));
            changed->tick(look, since.back());
        }
        changed->settle(look);

        auto fresh = std::make_unique<Rig>();
        fresh->check_writes = false;
        fresh->open(area);
        fresh->settle(look);
        for (const auto &piece : since) {
            fresh->tick(look, piece);
        }
        fresh->settle(look);
        TEST_ASSERT_EQUAL_HEX16_ARRAY(fresh->screen.data(), changed->screen.data(), fresh->screen.size());
    }
}

// Rows of the bar in a column of the wave
int bar_at(const Rig &rig, int x) {
    int rows = 0;
    for (int y = 1; y < rig.area.height - 1; ++y) {
        rows += rig.at(x, y) == kWaveColor;
    }
    return rows;
}

int bar_for(int peak, int height) {
    return std::clamp(static_cast<int>(std::lround(peak * height / (0.6 * 32767))), 1, height - 2);
}

void a_wave_scrolls_in_from_the_right() {
    for (const int width : {1232, 1001}) {
        const Area area = {.left = 0, .top = 0, .width = width, .height = 196, .curve_height = 62};
        const Look look = {.show = Show::MicrophoneWave};
        auto rig = std::make_unique<Rig>();
        rig->open(area);
        rig->settle(look);
        std::vector<int> peaks;
        for (int i = 0; i < 700; ++i) {  // More than twice round
            const int peak = (i * 331) % 24000;
            std::vector<int16_t> column(800, 0);
            column[i % 800] = static_cast<int16_t>(i % 2 ? peak : -peak);
            peaks.push_back(peak);
            rig->check_writes = i % 37 == 0;
            rig->tick(look, column);
            if (i % 101 != 0 && i != 699) {
                continue;
            }
            for (int x = 0; x < width; ++x) {
                const int back = (width - 1 - x) / 4;
                const int in_column = 3 - (width - 1 - x) % 4;
                const bool there = back <= i && in_column < 3;
                TEST_ASSERT_EQUAL(there ? bar_for(peaks[i - back], 196) : 0, bar_at(*rig, x));
                TEST_ASSERT_EQUAL_HEX16(kRuleColor, rig->at(x, 0));
                TEST_ASSERT_EQUAL_HEX16(kRuleColor, rig->at(x, 195));
            }
        }
        // Symmetrical: silence is a thin line in the middle, a loud sound fills all but the edges
        rig->tick(look, std::vector<int16_t>(800, 0));
        TEST_ASSERT_EQUAL(1, bar_at(*rig, width - 4));
        TEST_ASSERT_EQUAL_HEX16(kWaveColor, rig->at(width - 4, 97));
        rig->tick(look, std::vector<int16_t>(800, -32768));
        TEST_ASSERT_EQUAL(194, bar_at(*rig, width - 4));
    }
}

void a_wave_after_the_spectrum_shows_nothing_of_it() {
    Sound sound{.tones = {{900, 8000}}, .noise = 3000};
    const Look spectrum = {.filter_low_hz = 300, .filter_high_hz = 2700};
    const Look wave = {.show = Show::RadioWave};
    auto rig = std::make_unique<Rig>();
    rig->open(kNormal);
    rig->settle(spectrum);
    play(*rig, spectrum, sound, 100);
    rig->tick(wave);
    for (int y = 1; y < kNormal.height - 1; ++y) {
        for (int x = 0; x < kNormal.width; ++x) {
            TEST_ASSERT_EQUAL_HEX16(kBlack, rig->at(x, y));
        }
    }
    play(*rig, wave, sound, 10);
    rig->tick(spectrum);  // Back: an empty waterfall
    for (int y = kNormal.curve_height; y < kNormal.height; ++y) {
        TEST_ASSERT_EQUAL_HEX16(kBlack, rig->at(100, y));
    }
}

void areas_that_do_not_fit_are_refused() {
    auto rig = std::make_unique<Rig>();
    for (const Area &area : {Area{.width = 1233, .height = 100}, Area{.width = 100, .height = 197},
                             Area{.width = 8, .height = 100}, Area{.width = 100, .height = 100, .curve_height = 101}}) {
        TEST_ASSERT_FALSE(rig->view->open(area));
        std::array<Blit, View::kMaxBlits> blits;
        rig->view->begin({});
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

void write_ppm(const std::string &path, const Rig &rig) {
    FILE *file = std::fopen(path.c_str(), "wb");
    TEST_ASSERT_NOT_NULL(file);
    std::fprintf(file, "P6\n%d %d\n255\n", rig.area.width, rig.area.height);
    for (const uint16_t pixel : rig.screen) {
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

    const Look voice = {.low_hz = 0, .high_hz = 3600, .filter_low_hz = 200, .filter_high_hz = 2800};
    rig->open(kNormal);
    rig->settle(voice);
    for (int i = 0; i < 140; ++i) {
        rig->tick(voice, speech(i * kTickSamples, kTickSamples, random));
    }
    write_ppm(folder + "/spectrum_voice.ppm", *rig);

    const Look cw = {.low_hz = 400, .high_hz = 1000, .filter_low_hz = 450, .filter_high_hz = 950, .pitch_hz = 700};
    rig->open(kNormal);
    rig->settle(cw);
    Sound keyed{.tones = {{700, 0}, {560, 0}, {840, 0}}, .noise = 400};
    for (int i = 0; i < 140; ++i) {
        keyed.tones[0].amplitude = (i / 3) % 4 != 3 ? 6000 : 0;
        keyed.tones[1].amplitude = (i / 7) % 2 == 0 ? 1500 : 0;
        keyed.tones[2].amplitude = (i / 11) % 3 != 0 ? 500 : 0;
        rig->tick(cw, keyed.take(kTickSamples));
    }
    write_ppm(folder + "/spectrum_cw.ppm", *rig);

    const Look wave = {.show = Show::MicrophoneWave};
    rig->settle(wave);
    for (int i = 0; i < 180; ++i) {
        rig->tick(wave, speech(i * kTickSamples, kTickSamples, random));
    }
    write_ppm(folder + "/wave.ppm", *rig);
}

}  // namespace

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(a_sine_appears_at_its_column_on_each_scale);
    RUN_TEST(curve_and_waterfall_agree);
    RUN_TEST(filter_and_pitch_lines_are_where_they_belong);
    RUN_TEST(nothing_but_the_baseline_and_lines_without_sound);
    RUN_TEST(another_scale_starts_an_empty_waterfall);
    RUN_TEST(equal_to_a_complete_redraw);
    RUN_TEST(a_wave_scrolls_in_from_the_right);
    RUN_TEST(a_wave_after_the_spectrum_shows_nothing_of_it);
    RUN_TEST(areas_that_do_not_fit_are_refused);
    RUN_TEST(the_decimator_lets_no_aliases_through);
    if (argc > 1) {
        write_pictures(argv[1]);
    }
    return UNITY_END();
}
