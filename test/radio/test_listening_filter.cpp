#include "listening_filter.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <string>
#include <vector>

#include "unity.h"

using namespace radio;

namespace {

constexpr int kUsb = 2, kCw = 3, kFm = 4, kAm = 5, kFsk = 6;

// ---- What the filter does: the commands and the filter of the speaker, in their order

struct Sent {
    std::string text;
    uint32_t at = 0;
};
std::vector<Sent> s_sent;
std::vector<std::string> s_log;  // The same, with each change of the speaker
std::optional<ListeningEdges> s_speaker;
uint32_t s_now = 0;
bool s_queue_full = false;

bool send(const char *message) {
    if (s_queue_full) return false;
    s_sent.push_back({message, s_now});
    s_log.push_back(message);
    return true;
}

void hear(std::optional<ListeningEdges> edges) {
    s_speaker = edges;
    s_log.push_back(edges ? "hear " + std::to_string(edges->low_hz) + "-" + std::to_string(edges->high_hz) : "hear off");
}

bool is_question(const std::string &message) { return message.size() == 3; }

// The commands that set something
std::string set_commands() {
    std::string result;
    for (const Sent &sent : s_sent) {
        if (!is_question(sent.text)) result += sent.text;
    }
    return result;
}

void forget_sent() {
    s_sent.clear();
    s_log.clear();
}

// ---- A radio that keeps a filter of its own for every mode and for A and B, as the real one does

struct Values {
    int sh = 9, sl = 3;  // 2800 and 200
    int fw = 500, shift = 700;
    bool operator==(const Values &) const = default;
};

struct Radio {
    int mode = kUsb;
    bool data = false;
    bool width_shift = false, data_width_shift = false;
    int filter = 1;
    int pitch = 700;
    std::array<std::array<Values, 2>, 5> kept = {};

    Radio() {
        kept[4][0] = kept[4][1] = {.sh = 1, .sl = 1};  // AM: 100 to 3000
        kept[3][0] = kept[3][1] = {.fw = 250};         // FSK
    }
    int group() const {
        if (mode == kCw) return 2;
        if (mode == kFsk) return 3;
        if (mode == kAm) return 4;
        return data ? 1 : 0;
    }
    Values &values() { return kept[group()][filter - 1]; }
    FilterReadings readings() {
        const Values &v = values();
        return {.cat_mode = mode, .data = data, .width_shift = width_shift, .data_width_shift = data_width_shift,
                .filter = filter, .sh = v.sh, .sl = v.sl, .fw_hz = v.fw, .pitch_hz = pitch, .shift_hz = v.shift,
                .notch = 0, .notch_position = 40};
    }
    void take(const std::string &message) {
        if (is_question(message)) return;
        const std::string name = message.substr(0, 2);
        const int number = std::atoi(message.c_str() + (name == "IS" ? 3 : 2));
        if (name == "SH") values().sh = number;
        if (name == "SL") values().sl = number;
        if (name == "FW") values().fw = number;
        if (name == "IS") values().shift = number;
    }
};

struct Bench {
    ListeningFilter filter{send, hear};
    Radio radio;
    // The view of SSB up to a voice, which most tests are about. The wide one, the default, has tests of its own
    ListeningFilter::Radio inputs = {
        .readings = {}, .heard = true, .call = true, .may_change = true, .answered = true, .wide_view = false};
    size_t taken = 0;  // Commands the radio has got

    explicit Bench(const ListeningState &state = {}) {
        forget_sent();
        s_speaker.reset();
        s_queue_full = false;
        s_now = 10'000;
        filter.restore(state);
    }
    void tick() {
        inputs.readings = radio.readings();
        filter.tick(s_now, inputs);
    }
    void run(uint32_t ms) {
        for (const uint32_t end = s_now + ms; s_now < end; s_now += 20) {
            if (inputs.heard) {  // The radio takes what was sent a moment ago
                taken = std::min(taken, s_sent.size());
                while (taken < s_sent.size()) radio.take(s_sent[taken++].text);
            }
            tick();
        }
    }
    void forget() {
        forget_sent();
        taken = 0;
    }
    bool toggle() {
        tick();
        return filter.toggle();
    }
    void switch_on() {
        run(1500);
        TEST_ASSERT_TRUE(toggle());
        run(3000);
    }
    void switch_off() {
        TEST_ASSERT_TRUE(toggle());
        run(3000);
    }
};

#define EXPECT_SPEAKER(low, high)                                  \
    do {                                                           \
        TEST_ASSERT_TRUE(s_speaker.has_value());                   \
        TEST_ASSERT_EQUAL_INT((low), s_speaker->low_hz);           \
        TEST_ASSERT_EQUAL_INT((high), s_speaker->high_hz);         \
    } while (false)
#define EXPECT_NO_SPEAKER() TEST_ASSERT_FALSE(s_speaker.has_value())
// The width and center of the pictures
#define EXPECT_SHOWN(width, center)                                      \
    do {                                                                 \
        TEST_ASSERT_TRUE(bench.filter.view().has_value());               \
        TEST_ASSERT_EQUAL_INT((width), bench.filter.view()->width_hz);   \
        TEST_ASSERT_EQUAL_INT((center), bench.filter.view()->center_hz); \
    } while (false)

bool any_opened(const ListeningFilter &filter) {
    return std::ranges::any_of(filter.state().places, [](const auto &place) { return place.opened != 0; });
}

// ---- On and off

void check_on_and_off(Bench &bench, const Values &before, const Values &open, int low, int high) {
    bench.radio.values() = before;
    bench.switch_on();
    TEST_ASSERT_TRUE(bench.filter.on());
    EXPECT_SPEAKER(low, high);
    TEST_ASSERT_TRUE(bench.radio.values() == open);
    bench.switch_off();
    TEST_ASSERT_FALSE(bench.filter.on());
    EXPECT_NO_SPEAKER();
    TEST_ASSERT_TRUE(bench.radio.values() == before);
    TEST_ASSERT_FALSE(any_opened(bench.filter));
    TEST_ASSERT_FALSE(bench.filter.working());
}

void test_on_and_off_give_back_the_same_filter() {
    {
        Bench bench;  // SSB with cuts: 200 to 2800
        check_on_and_off(bench, {.sh = 9, .sl = 3}, {.sh = 11, .sl = 0}, 200, 2800);
    }
    {
        Bench bench;  // Cuts at both ends: more than the speaker takes
        check_on_and_off(bench, {.sh = 13, .sl = 0}, {.sh = 13, .sl = 0}, 50, 5000);
    }
    {
        Bench bench;
        bench.radio.mode = kAm;
        check_on_and_off(bench, {.sh = 1, .sl = 1}, {.sh = 3, .sl = 0}, 100, 3000);
    }
    {
        Bench bench;  // Width 1500, shift 1200: the widest with the shift in the middle is 2500 and 1500
        bench.radio.width_shift = true;
        check_on_and_off(bench, {.sh = 2, .sl = 11}, {.sh = 5, .sl = 13}, 450, 1950);
    }
    {
        Bench bench;  // Width 2500 at 1000 reaches below 0
        bench.radio.data = true;
        bench.radio.data_width_shift = true;
        check_on_and_off(bench, {.sh = 0, .sl = 13}, {.sh = 5, .sl = 13}, 50, 2250);
    }
    {
        Bench bench;
        bench.radio.mode = kCw;
        check_on_and_off(bench, {.fw = 500, .shift = 800}, {.fw = 2500, .shift = 700}, 550, 1050);
    }
    {
        Bench bench;
        bench.radio.mode = kCw;
        bench.radio.pitch = 600;
        check_on_and_off(bench, {.fw = 2000, .shift = 700}, {.fw = 2500, .shift = 600}, 50, 1700);
    }
    {
        Bench bench;  // FSK: the tones stand 1500 above the pitch
        bench.radio.mode = kFsk;
        Values before = bench.radio.values();
        before.fw = 500;
        Values open = before;
        open.fw = 1500;
        check_on_and_off(bench, before, open, 1950, 2450);
    }
}

void test_the_speaker_has_its_filter_before_the_radio_is_opened() {
    Bench bench;
    bench.switch_on();
    const auto first_set = std::ranges::find_if(s_log, [](const std::string &line) { return line.starts_with("SL0"); });
    const auto speaker = std::ranges::find(s_log, "hear 200-2800");
    TEST_ASSERT_TRUE(speaker != s_log.end() && first_set != s_log.end() && speaker < first_set);
    // And it stays until the radio has its filter back
    bench.forget();
    bench.switch_off();
    const auto off = std::ranges::find(s_log, "hear off");
    const auto last_set = std::ranges::find(s_log, "SH09;");
    TEST_ASSERT_TRUE(off != s_log.end() && last_set != s_log.end() && last_set < off);
}

void test_the_speaker_goes_off_without_an_answer_after_a_second() {
    Bench bench;
    bench.switch_on();
    TEST_ASSERT_TRUE(bench.toggle());
    for (uint32_t ms = 0; ms < 900; ms += 20, s_now += 20) bench.tick();  // The radio takes nothing
    EXPECT_SPEAKER(200, 2800);
    for (uint32_t ms = 0; ms < 400; ms += 20, s_now += 20) bench.tick();
    EXPECT_NO_SPEAKER();
    TEST_ASSERT_TRUE(any_opened(bench.filter));  // Not forgotten: it is looked at again the next time
    bench.run(1000);                             // The commands arrive after all
    bench.radio.mode = kCw;
    bench.run(3000);
    bench.radio.mode = kUsb;
    bench.run(3000);
    TEST_ASSERT_FALSE(any_opened(bench.filter));
}

void test_it_is_offered_where_the_mode_has_it() {
    Bench bench;
    for (const int mode : {1, kUsb, kCw, 7, kAm, kFsk, 9}) {
        bench.radio.mode = mode;
        bench.tick();
        TEST_ASSERT_TRUE(bench.filter.offered());
    }
    for (const int mode : {0, kFm}) {
        bench.radio.mode = mode;
        bench.tick();
        TEST_ASSERT_FALSE(bench.filter.offered());
        TEST_ASSERT_FALSE(bench.filter.toggle());
    }
    bench.radio.mode = kUsb;
    bench.inputs.call = false;
    bench.tick();
    TEST_ASSERT_FALSE(bench.filter.offered());
}

void test_in_fm_the_speaker_has_no_filter() {
    Bench bench;
    bench.switch_on();
    bench.radio.mode = kFm;
    bench.forget();
    bench.run(3000);
    EXPECT_NO_SPEAKER();
    TEST_ASSERT_TRUE(s_sent.empty());
    bench.radio.mode = kUsb;
    bench.run(100);
    EXPECT_SPEAKER(200, 2800);
}

// ---- Places

void test_each_mode_and_each_of_a_and_b_has_its_place() {
    Bench bench;
    bench.radio.kept[0][1] = {.sh = 5, .sl = 5};  // B: 400 to 2000
    bench.radio.kept[2][0] = {.fw = 300, .shift = 700};
    bench.switch_on();

    bench.radio.filter = 2;
    bench.run(100);
    EXPECT_NO_SPEAKER();  // Never listened at: the radio's own filter is heard
    bench.run(3000);
    EXPECT_SPEAKER(400, 2000);
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 11, .sl = 0}));

    bench.radio.filter = 1;
    bench.run(20);
    EXPECT_SPEAKER(200, 2800);  // At once

    bench.radio.mode = kCw;
    bench.run(3000);
    EXPECT_SPEAKER(550, 850);
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.fw = 2500, .shift = 700}));

    bench.radio.mode = kUsb;
    bench.radio.data = true;
    bench.radio.kept[1][0] = {.sh = 7, .sl = 4};  // SSB-DATA is another place than SSB
    bench.run(3000);
    EXPECT_SPEAKER(300, 2400);
}

void test_off_elsewhere_gives_back_when_the_place_is_entered() {
    Bench bench;
    bench.switch_on();  // SSB A
    bench.radio.mode = kCw;
    bench.run(3000);
    bench.switch_off();
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.fw = 500, .shift = 700}));
    TEST_ASSERT_TRUE(any_opened(bench.filter));  // SSB

    bench.radio.mode = kUsb;
    bench.run(100);
    EXPECT_SPEAKER(200, 2800);  // The radio there is still open
    bench.run(3000);
    EXPECT_NO_SPEAKER();
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 9, .sl = 3}));
    TEST_ASSERT_FALSE(any_opened(bench.filter));
}

void test_a_filter_the_operator_has_set_is_not_given_back_over() {
    Bench bench;
    bench.switch_on();
    bench.radio.mode = kCw;
    bench.run(3000);
    bench.switch_off();
    bench.radio.kept[0][0] = {.sh = 8, .sl = 0};  // The high cut of SSB was set on the radio, the low one not
    bench.radio.mode = kUsb;
    bench.forget();
    bench.run(3000);
    TEST_ASSERT_EQUAL_STRING("SL03;", set_commands().c_str());
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 8, .sl = 3}));
    TEST_ASSERT_FALSE(any_opened(bench.filter));
}

void test_a_place_left_before_it_has_settled_is_not_touched() {
    Bench bench;
    bench.switch_on();
    bench.radio.mode = kCw;
    bench.forget();
    bench.run(500);
    bench.radio.mode = kUsb;
    bench.run(3000);
    TEST_ASSERT_EQUAL_STRING("SL00;SH11;", set_commands().c_str());  // SSB alone, which was entered again
    TEST_ASSERT_TRUE(bench.radio.kept[2][0] == Values{});
}

// The values of a new mode arrive one after another, in any order. Nothing is taken or set before the last one
void test_a_new_mode_in_every_order() {
    using Field = int FilterReadings::*;
    constexpr Field kFields[] = {&FilterReadings::cat_mode, &FilterReadings::filter, &FilterReadings::fw_hz,
                                 &FilterReadings::shift_hz, &FilterReadings::pitch_hz};
    constexpr int kNew[] = {kCw, 2, 400, 800, 600};
    std::array<int, 5> order;
    std::iota(order.begin(), order.end(), 0);
    do {
        Bench bench;
        bench.switch_on();
        FilterReadings readings = bench.radio.readings();  // Before the change: still with the values of another mode
        const auto stay = [&](uint32_t ms) {
            for (const uint32_t end = s_now + ms; s_now < end; s_now += 20) {
                bench.inputs.readings = readings;
                bench.filter.tick(s_now, bench.inputs);
            }
        };
        bench.forget();
        for (const int i : order) {
            TEST_ASSERT_EQUAL_STRING("", set_commands().c_str());
            readings.*kFields[i] = kNew[i];
            stay(400);
        }
        stay(3000);
        TEST_ASSERT_EQUAL_STRING("FW2500;IS 0600;", set_commands().c_str());
        EXPECT_SPEAKER(600, 1000);  // 400 wide at 800, of filter B
        const ListeningState::Place &place = bench.filter.state().places[2 * 2 + 1];
        TEST_ASSERT_EQUAL_INT(600, place.low_hz);
        TEST_ASSERT_EQUAL_INT(1000, place.high_hz);
    } while (std::next_permutation(order.begin(), order.end()));
}

// DA, the filter and its values, as when DATA goes on at another filter
void test_data_in_every_order() {
    std::array<int, 4> order;
    std::iota(order.begin(), order.end(), 0);
    do {
        Bench bench;
        bench.switch_on();
        FilterReadings readings = bench.radio.readings();
        bench.forget();
        for (const int i : order) {
            TEST_ASSERT_EQUAL_STRING("", set_commands().c_str());
            if (i == 0) readings.data = true;
            if (i == 1) readings.filter = 2;
            if (i == 2) readings.sh = 7;
            if (i == 3) readings.sl = 4;
            for (const uint32_t end = s_now + 400; s_now < end; s_now += 20) {
                bench.inputs.readings = readings;
                bench.filter.tick(s_now, bench.inputs);
            }
        }
        for (const uint32_t end = s_now + 3000; s_now < end; s_now += 20) bench.filter.tick(s_now, bench.inputs);
        TEST_ASSERT_EQUAL_STRING("SL00;SH11;", set_commands().c_str());
        EXPECT_SPEAKER(300, 2400);
    } while (std::next_permutation(order.begin(), order.end()));
}

// ---- Restart

void test_after_a_restart_it_goes_on() {
    ListeningState saved;
    {
        Bench bench;
        bench.switch_on();
        saved = bench.filter.state();
    }
    Bench bench(saved);
    bench.radio.values() = {.sh = 11, .sl = 0};  // The radio is still open
    bench.radio.mode = 0;                        // Nothing told yet
    bench.tick();
    TEST_ASSERT_TRUE(bench.filter.on());
    EXPECT_SPEAKER(200, 2800);
    bench.radio.mode = kUsb;
    bench.run(3000);
    EXPECT_SPEAKER(200, 2800);  // Not the wide one of the radio
    TEST_ASSERT_TRUE(bench.filter.state() == saved);
    bench.switch_off();
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 9, .sl = 3}));
}

void test_after_a_restart_while_off_the_radio_gets_its_filter_back() {
    ListeningState saved;
    {
        Bench bench;
        bench.switch_on();
        bench.radio.mode = kCw;
        bench.run(3000);
        bench.switch_off();
        saved = bench.filter.state();
    }
    Bench bench(saved);
    bench.radio.values() = {.sh = 11, .sl = 0};
    bench.run(3000);
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 9, .sl = 3}));
    TEST_ASSERT_FALSE(any_opened(bench.filter));
}

// ---- Lost, on the air, locked

void test_the_link_lost_while_the_radio_is_opened() {
    Bench bench;
    bench.run(1500);
    TEST_ASSERT_TRUE(bench.toggle());
    while (set_commands().empty()) bench.run(20);
    bench.inputs.heard = false;
    bench.forget();
    bench.run(5000);
    TEST_ASSERT_TRUE(s_sent.empty());
    EXPECT_SPEAKER(200, 2800);  // It stays
    bench.inputs.heard = true;
    bench.run(3000);
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 11, .sl = 0}));
    EXPECT_SPEAKER(200, 2800);
    bench.switch_off();
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 9, .sl = 3}));
}

void test_the_link_lost_while_the_filter_is_given_back() {
    Bench bench;
    bench.switch_on();
    bench.forget();
    TEST_ASSERT_TRUE(bench.toggle());
    bench.run(60);  // The first command
    TEST_ASSERT_EQUAL_STRING("SL03;", set_commands().c_str());
    bench.radio.take("SL03;");
    bench.inputs.heard = false;
    bench.run(2000);
    bench.inputs.heard = true;
    bench.forget();
    bench.run(3000);
    TEST_ASSERT_EQUAL_STRING("SH09;", set_commands().c_str());
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 9, .sl = 3}));
    TEST_ASSERT_FALSE(any_opened(bench.filter));
}

void test_the_call_ends() {
    Bench bench;
    bench.switch_on();
    bench.inputs.call = false;
    bench.run(3000);
    EXPECT_NO_SPEAKER();
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 9, .sl = 3}));  // Not left open while nobody listens here
    TEST_ASSERT_TRUE(bench.filter.on());
    bench.inputs.call = true;
    bench.run(3000);
    EXPECT_SPEAKER(200, 2800);
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 11, .sl = 0}));
}

void test_nothing_is_done_on_the_air_or_locked() {
    Bench bench;
    bench.run(1500);
    bench.inputs.may_change = false;
    bench.forget();
    TEST_ASSERT_FALSE(bench.toggle());
    TEST_ASSERT_FALSE(bench.filter.on());
    bench.inputs.may_change = true;
    bench.switch_on();

    bench.inputs.may_change = false;
    bench.forget();
    bench.radio.mode = kCw;
    bench.run(5000);
    TEST_ASSERT_TRUE(s_sent.empty());
    TEST_ASSERT_FALSE(bench.toggle());
    bench.filter.turn_width(1);
    bench.filter.reset();
    TEST_ASSERT_TRUE(s_sent.empty());
    bench.inputs.may_change = true;  // What was wanted is done now
    bench.run(3000);
    TEST_ASSERT_EQUAL_STRING("FW2500;IS 0700;", set_commands().c_str());
    EXPECT_SPEAKER(450, 950);
}

void test_on_the_air_in_the_middle() {
    Bench bench;
    bench.switch_on();
    bench.forget();
    TEST_ASSERT_TRUE(bench.toggle());
    bench.run(60);
    bench.inputs.may_change = false;
    bench.run(5000);
    TEST_ASSERT_EQUAL_STRING("SL03;", set_commands().c_str());
    EXPECT_SPEAKER(200, 2800);
    bench.inputs.may_change = true;
    bench.run(3000);
    TEST_ASSERT_EQUAL_STRING("SL03;SH09;", set_commands().c_str());
    EXPECT_NO_SPEAKER();
    TEST_ASSERT_FALSE(any_opened(bench.filter));
}

// ---- The radio's filter set elsewhere, and quiet

void test_a_filter_set_elsewhere_is_left_alone() {
    Bench bench;
    bench.switch_on();
    bench.forget();
    bench.radio.values() = {.sh = 6, .sl = 4};
    bench.run(60'000);
    TEST_ASSERT_TRUE(s_sent.empty());
    EXPECT_SPEAKER(200, 2800);
    bench.radio.filter = 2;  // Opened again only when the place is entered anew
    bench.run(3000);
    bench.forget();
    bench.radio.filter = 1;
    bench.run(60'000);
    TEST_ASSERT_EQUAL_STRING("SL00;SH11;", set_commands().c_str());
}

void test_nothing_is_sent_while_nothing_changes() {
    for (const bool on : {false, true}) {
        Bench bench;
        if (on) {
            bench.switch_on();
        } else {
            bench.run(3000);
        }
        bench.forget();
        bench.run(60'000);
        TEST_ASSERT_TRUE(s_sent.empty());
        TEST_ASSERT_TRUE(s_log.empty());
    }
}

void test_at_most_ten_messages_a_second_and_a_full_queue() {
    Bench bench;
    bench.run(1500);
    s_queue_full = true;
    TEST_ASSERT_TRUE(bench.toggle());
    bench.run(2000);
    TEST_ASSERT_TRUE(s_sent.empty());
    s_queue_full = false;
    bench.run(3000);
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 11, .sl = 0}));
    for (size_t i = 1; i < s_sent.size(); i++) {
        TEST_ASSERT_TRUE(s_sent[i].at - s_sent[i - 1].at >= ListeningFilter::kIntervalMs);
    }
}

// ---- The knob

void test_the_knob_with_cuts() {
    Bench bench;
    bench.switch_on();
    bench.forget();
    bench.filter.turn_width(2);  // WIDTH is the low cut, 50 a click
    EXPECT_SPEAKER(300, 2800);
    bench.filter.turn_shift(-3, 5);  // SHIFT the high cut, and no faster when turned fast
    EXPECT_SPEAKER(300, 2650);
    bench.run(2000);
    TEST_ASSERT_TRUE(s_sent.empty());  // The radio stays open

    bench.filter.turn_width(-9);
    bench.filter.turn_width(-9);
    EXPECT_SPEAKER(50, 2650);
    for (int i = 0; i < 9; i++) bench.filter.turn_width(9);
    EXPECT_SPEAKER(2450, 2650);  // The cuts stay 200 apart
    for (int i = 0; i < 9; i++) bench.filter.turn_shift(-9, 1);
    EXPECT_SPEAKER(2450, 2650);
    for (int i = 0; i < 9; i++) bench.filter.turn_shift(9, 1);
    EXPECT_SPEAKER(2450, 3400);  // The radio lets no more through
}

void test_a_filter_wider_than_a_voice_stays_so() {
    Bench bench;
    bench.radio.values() = {.sh = 12, .sl = 3};  // 200 to 4000
    bench.switch_on();
    EXPECT_SPEAKER(200, 4000);
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 13, .sl = 0}));
    bench.filter.turn_shift(-9, 1);
    bench.filter.turn_shift(-9, 1);
    EXPECT_SPEAKER(200, 3100);
    for (int i = 0; i < 9; i++) bench.filter.turn_shift(9, 1);
    EXPECT_SPEAKER(200, 5000);
    // Narrower after a restart, the radio is still as it was opened, and gets the filter back
    bench.filter.reset();
    const ListeningState kept = bench.filter.state();
    const Radio radio = bench.radio;
    Bench again(kept);
    again.radio = radio;
    again.run(3000);
    TEST_ASSERT_TRUE(again.radio.values() == (Values{.sh = 13, .sl = 0}));
    again.switch_off();
    TEST_ASSERT_TRUE(again.radio.values() == (Values{.sh = 8, .sl = 4}));  // 300 to 2600, the step below 2700
    TEST_ASSERT_FALSE(any_opened(again.filter));
}

void test_the_knob_in_cw() {
    Bench bench;
    bench.radio.mode = kCw;
    bench.switch_on();  // 450 to 950
    bench.filter.turn_width(-1);
    EXPECT_SPEAKER(500, 900);
    bench.filter.turn_width(3);  // 500, 600, 800
    EXPECT_SPEAKER(300, 1100);
    bench.filter.turn_width(-9);
    bench.filter.turn_width(-9);
    EXPECT_SPEAKER(675, 725);  // 50 is the narrowest
    bench.filter.turn_shift(1, 1);
    EXPECT_SPEAKER(685, 735);
    bench.filter.turn_shift(-2, 5);
    EXPECT_SPEAKER(585, 635);
    for (int i = 0; i < 20; i++) bench.filter.turn_shift(-9, 5);
    EXPECT_SPEAKER(50, 100);
    for (int i = 0; i < 20; i++) bench.filter.turn_shift(9, 5);
    EXPECT_SPEAKER(4950, 5000);
    bench.filter.turn_width(9);  // The center stays, and the end cuts what is heard
    bench.filter.turn_width(9);
    EXPECT_SPEAKER(3725, 5000);
    EXPECT_SHOWN(2500, 4975);
}

void test_the_knob_with_width_and_shift_and_in_fsk() {
    Bench bench;
    bench.radio.width_shift = true;
    bench.radio.values() = {.sh = 5, .sl = 11};  // 1500 at 1500
    bench.radio.kept[3][0] = {.fw = 500};
    bench.switch_on();
    bench.filter.turn_width(1);
    EXPECT_SPEAKER(500, 2500);
    bench.filter.turn_shift(5, 2);
    EXPECT_SPEAKER(600, 2600);
    bench.radio.mode = kFsk;
    bench.run(3000);
    EXPECT_SPEAKER(1950, 2450);
    bench.filter.turn_width(-1);
    EXPECT_SPEAKER(2000, 2400);
    bench.filter.turn_shift(1, 1);  // The radio has no shift here, the display has
    EXPECT_SPEAKER(2010, 2410);
}

void test_the_knob_held() {
    const auto check = [](int mode, bool data, int low, int high) {
        Bench bench;
        bench.radio.mode = mode;
        bench.radio.data = data;
        bench.switch_on();
        bench.filter.turn_width(1);
        bench.filter.reset();
        EXPECT_SPEAKER(low, high);
    };
    check(kUsb, false, 300, 2700);
    check(kUsb, true, 250, 2750);
    check(kAm, false, 100, 3000);
    check(kCw, false, 450, 950);
    check(kFsk, false, 1950, 2450);
}

void test_no_change_while_it_is_off_or_not_yet_taken() {
    Bench bench;
    bench.run(1500);
    bench.filter.turn_width(1);
    bench.filter.reset();
    EXPECT_NO_SPEAKER();
    TEST_ASSERT_TRUE(bench.toggle());
    bench.filter.turn_width(1);  // The radio's filter is not taken yet
    bench.run(3000);
    EXPECT_SPEAKER(200, 2800);
}

// What the operator has set is what the radio gets back, to the nearest of its steps
void test_off_after_a_change_gives_the_nearest_steps() {
    Bench bench;
    bench.switch_on();
    bench.filter.turn_width(3);   // 350
    bench.filter.turn_shift(-3, 1);  // 2650
    bench.switch_off();
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 8, .sl = 4}));  // 2650 gives 2600, 350 between two gives 300
}

// ---- A finger

void test_a_finger_pulls_the_listening_filter() {
    Bench bench;
    bench.radio.values() = {.sh = 12, .sl = 3};  // 4000: the radio is opened beyond the voice
    bench.switch_on();
    bench.filter.turn_shift(-24, 1);
    EXPECT_SPEAKER(200, 2800);
    bench.forget();
    const float per_hz = 0.1f;
    bench.filter.hold(FilterControl::LowCut);
    bench.filter.pull(30, per_hz);  // 300 Hz
    EXPECT_SPEAKER(500, 2800);
    bench.filter.release();
    bench.filter.hold(FilterControl::HighCut);
    bench.filter.pull(-52, per_hz);  // 2280: in steps of 50
    EXPECT_SPEAKER(500, 2300);
    TEST_ASSERT_EQUAL_INT(3600, bench.filter.ruler().to_hz);
    bench.filter.pull(1000, per_hz);
    EXPECT_SPEAKER(500, 5000);
    TEST_ASSERT_EQUAL_INT(5200, bench.filter.ruler().to_hz);  // It did not fit
    bench.filter.pull(-52, per_hz);
    TEST_ASSERT_EQUAL_INT(5200, bench.filter.ruler().to_hz);  // It stands still while the filter fits
    bench.filter.release();
    bench.run(100);
    TEST_ASSERT_EQUAL_INT(3600, bench.filter.ruler().to_hz);
    bench.filter.pull(10, per_hz);  // No finger
    EXPECT_SPEAKER(500, 2300);
    bench.run(2000);
    TEST_ASSERT_TRUE(s_sent.empty());
}

void test_a_finger_on_width_and_shift() {
    Bench bench;
    bench.radio.mode = kCw;
    bench.switch_on();  // 500 at 700
    bench.filter.hold(FilterControl::Width);
    bench.filter.pull(29, 0.1f);  // 790: the nearest width is 800
    EXPECT_SPEAKER(300, 1100);
    bench.filter.pull(1000, 0.1f);  // 2500, the center stays
    EXPECT_SPEAKER(50, 1950);
    EXPECT_SHOWN(2500, 700);
    bench.filter.pull(0, 0.1f);  // And comes back
    EXPECT_SPEAKER(450, 950);
    bench.filter.release();
    bench.filter.hold(FilterControl::Shift);
    bench.filter.pull(12.3f, 0.1f);  // 123 Hz, in steps of 10
    EXPECT_SPEAKER(570, 1070);
}

// ---- A filter that reaches past an end: CW at a pitch of 650

void switch_on_at_650(Bench &bench, int fw) {
    bench.radio.mode = kCw;
    bench.radio.pitch = 650;
    bench.radio.values() = {.fw = fw, .shift = 650};
    bench.switch_on();
}

void turn_width_down_to_200(Bench &bench) {
    for (int i = 0; i < 20 && bench.filter.view()->width_hz > 200; i++) bench.filter.turn_width(-1);
}

void test_width_down_from_a_cut_filter_keeps_the_center() {
    for (const int fw : {1500, 2000, 2500}) {
        Bench bench;
        switch_on_at_650(bench, fw);
        EXPECT_SPEAKER(50, 650 + fw / 2);
        EXPECT_SHOWN(fw, 650);
        turn_width_down_to_200(bench);
        EXPECT_SPEAKER(550, 750);
        EXPECT_SHOWN(200, 650);
    }
}

void test_width_to_the_end_and_back_keeps_the_center() {
    Bench bench;
    switch_on_at_650(bench, 500);
    for (int i = 0; i < 20; i++) bench.filter.turn_width(1);
    EXPECT_SPEAKER(50, 1900);
    bench.filter.turn_width(-1);  // From the wanted width, not from the cut one
    EXPECT_SHOWN(2000, 650);
    for (int i = 0; i < 20; i++) bench.filter.turn_width(1);
    turn_width_down_to_200(bench);
    EXPECT_SPEAKER(550, 750);
}

void test_a_finger_on_the_width_of_a_cut_filter() {
    Bench bench;
    switch_on_at_650(bench, 2500);
    bench.filter.hold(FilterControl::Width);
    bench.filter.pull(-50, 0.1f);  // 500 less
    EXPECT_SHOWN(2000, 650);
    bench.filter.release();
    bench.filter.hold(FilterControl::Width);
    bench.filter.pull(-180, 0.1f);
    EXPECT_SPEAKER(550, 750);
    bench.filter.pull(1000, 0.1f);
    EXPECT_SPEAKER(50, 1900);
    bench.filter.pull(-180, 0.1f);
    EXPECT_SPEAKER(550, 750);
}

void test_shift_from_a_cut_filter_does_not_jump() {
    for (const int way : {1, -1}) {
        Bench bench;
        switch_on_at_650(bench, 2500);
        bench.filter.turn_shift(way, 1);
        EXPECT_SHOWN(2500, 650 + way * 10);
        EXPECT_SPEAKER(50, 1900 + way * 10);
    }
    Bench bench;
    switch_on_at_650(bench, 2500);
    for (int i = 0; i < 30; i++) bench.filter.turn_shift(-9, 5);
    EXPECT_SHOWN(2500, 300);  // As low as the radio sets its own
    EXPECT_SPEAKER(50, 1550);
    for (int i = 0; i < 100; i++) bench.filter.turn_shift(9, 5);
    EXPECT_SHOWN(2500, 3750);  // Whole at the upper end
    EXPECT_SPEAKER(2500, 5000);
    bench.filter.turn_shift(-31, 10);
    EXPECT_SHOWN(2500, 650);  // And back to where it was
}

void test_a_finger_on_the_shift_of_a_cut_filter() {
    Bench bench;
    switch_on_at_650(bench, 2500);
    bench.filter.hold(FilterControl::Shift);
    bench.filter.pull(1, 0.1f);  // 10 Hz
    EXPECT_SHOWN(2500, 660);
    bench.filter.pull(-1, 0.1f);
    EXPECT_SHOWN(2500, 640);
    bench.filter.pull(-1000, 0.1f);
    EXPECT_SHOWN(2500, 300);
}

void test_off_gives_a_cut_filter_back_as_it_is_wanted() {
    Bench bench;
    switch_on_at_650(bench, 2500);
    bench.switch_off();
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.fw = 2500, .shift = 650}));
    TEST_ASSERT_TRUE(bench.toggle());
    bench.run(3000);
    bench.filter.turn_width(-1);
    bench.switch_off();
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.fw = 2000, .shift = 650}));
}

void test_fsk_and_width_and_shift_near_the_ends() {
    {
        Bench bench;  // Width 2500 at a shift of 1000
        bench.radio.width_shift = true;
        bench.radio.values() = {.sh = 0, .sl = 13};
        bench.switch_on();
        EXPECT_SPEAKER(50, 2250);
        EXPECT_SHOWN(2500, 1000);
        bench.filter.turn_width(-1);
        EXPECT_SHOWN(2000, 1000);
        bench.filter.turn_width(1);
        bench.filter.turn_shift(1, 1);
        EXPECT_SPEAKER(50, 2260);
        EXPECT_SHOWN(2500, 1010);
        turn_width_down_to_200(bench);
        EXPECT_SPEAKER(910, 1110);
    }
    Bench bench;  // FSK: the tones at 2200
    bench.radio.mode = kFsk;
    bench.radio.values().fw = 500;
    bench.switch_on();
    for (int i = 0; i < 300; i++) bench.filter.turn_shift(9, 5);
    EXPECT_SPEAKER(4500, 5000);
    for (int i = 0; i < 20; i++) bench.filter.turn_width(1);
    EXPECT_SPEAKER(3500, 5000);
    EXPECT_SHOWN(2500, 4750);
    turn_width_down_to_200(bench);
    EXPECT_SPEAKER(4650, 4850);
}

// As the settings keep it: the bytes of the state
void test_a_filter_below_0_is_kept_over_a_restart() {
    Bench first;
    switch_on_at_650(first, 2500);
    const Radio radio = first.radio;
    std::array<unsigned char, sizeof(ListeningState)> blob;
    const ListeningState saved = first.filter.state();
    std::memcpy(blob.data(), &saved, sizeof(saved));
    ListeningState loaded;
    std::memcpy(&loaded, blob.data(), sizeof(loaded));
    TEST_ASSERT_TRUE(std::ranges::any_of(loaded.places, [](const auto &place) { return place.low_hz == -600; }));

    Bench bench(loaded);
    bench.radio = radio;
    bench.run(3000);
    EXPECT_SPEAKER(50, 1900);
    EXPECT_SHOWN(2500, 650);
    bench.switch_off();
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.fw = 2500, .shift = 650}));
}

// ---- The view in SSB: up to 3400 or up to 5000

constexpr int kLsb = 1;
constexpr Values kOwn = {.sh = 9, .sl = 3}, kVoiceView = {.sh = 11, .sl = 0}, kWideView = {.sh = 13, .sl = 0};

// The setting, changed
void set_view(Bench &bench, bool wide) {
    bench.forget();
    bench.inputs.wide_view = wide;
    bench.run(3000);
}

uint8_t opened(const ListeningFilter &filter, int place = 0) { return filter.state().places[place].opened; }

void test_the_view_of_ssb_is_5000_unless_set_otherwise() {
    TEST_ASSERT_TRUE(ListeningFilter::Radio{}.wide_view);
    for (const int mode : {kLsb, kUsb}) {
        Bench bench;
        bench.inputs.wide_view = true;
        bench.radio.mode = mode;
        check_on_and_off(bench, kOwn, kWideView, 200, 2800);  // Heard is the same
        bench.switch_on();
        TEST_ASSERT_EQUAL_INT(ListeningState::kForWideView, opened(bench.filter));
        bench.forget();
        bench.run(60'000);
        TEST_ASSERT_TRUE(s_sent.empty());
        for (int i = 0; i < 9; i++) bench.filter.turn_shift(9, 1);
        EXPECT_SPEAKER(200, 5000);  // All that the radio lets through
    }
}

void test_the_view_does_not_touch_the_other_modes() {
    for (const bool data : {true, false}) {
        Bench bench;
        bench.inputs.wide_view = true;
        bench.radio.data = data;
        if (!data) bench.radio.mode = kAm;
        const Values before = bench.radio.values();
        bench.switch_on();
        const Values open = bench.radio.values();
        TEST_ASSERT_TRUE(open == (data ? kVoiceView : Values{.sh = 3, .sl = 0}));
        set_view(bench, false);
        TEST_ASSERT_TRUE(s_sent.empty());
        set_view(bench, true);
        TEST_ASSERT_TRUE(s_sent.empty());
        bench.switch_off();
        TEST_ASSERT_TRUE(bench.radio.values() == before);
    }
}

void test_a_change_of_the_view_opens_the_radio_anew() {
    Bench bench;
    bench.switch_on();
    TEST_ASSERT_TRUE(bench.radio.values() == kVoiceView);
    for (int i = 0; i < 2; i++) {
        set_view(bench, true);
        TEST_ASSERT_EQUAL_STRING("SH13;", set_commands().c_str());
        TEST_ASSERT_EQUAL_INT(ListeningState::kForWideView, opened(bench.filter));
        set_view(bench, false);
        TEST_ASSERT_EQUAL_STRING("SH11;", set_commands().c_str());
        TEST_ASSERT_EQUAL_INT(ListeningState::kForVoice, opened(bench.filter));
        for (const std::string &line : s_log) TEST_ASSERT_FALSE(line.starts_with("hear"));
        EXPECT_SPEAKER(200, 2800);
    }
    set_view(bench, true);
    bench.switch_off();  // The radio's own filter is not lost on the way
    TEST_ASSERT_TRUE(bench.radio.values() == kOwn);
    TEST_ASSERT_FALSE(any_opened(bench.filter));
}

void test_a_change_of_the_view_keeps_what_the_operator_has_set() {
    for (const bool wide : {true, false}) {  // To the wide view, and from it
        Bench bench;
        bench.inputs.wide_view = !wide;
        bench.switch_on();
        bench.radio.values().sh = 8;  // The high cut, on the radio
        set_view(bench, wide);
        TEST_ASSERT_EQUAL_STRING("", set_commands().c_str());
        TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 8, .sl = 0}));
        bench.switch_off();  // Here, where the values are known, the radio gets all of them back, as before
        TEST_ASSERT_TRUE(bench.radio.values() == kOwn);
    }
    Bench bench;
    bench.switch_on();
    bench.radio.values().sl = 4;  // The low cut
    set_view(bench, true);
    TEST_ASSERT_EQUAL_STRING("SH13;", set_commands().c_str());
    TEST_ASSERT_TRUE(bench.radio.values() == (Values{.sh = 13, .sl = 4}));
}

// What is heard past the end of a voice keeps the radio open for it
void test_back_from_the_wide_view_with_a_wide_listening_filter() {
    Bench bench;
    bench.inputs.wide_view = true;
    bench.switch_on();
    for (int i = 0; i < 9; i++) bench.filter.turn_shift(9, 1);
    set_view(bench, false);
    TEST_ASSERT_EQUAL_STRING("", set_commands().c_str());
    TEST_ASSERT_TRUE(bench.radio.values() == kWideView);
    EXPECT_SPEAKER(200, 5000);
    bench.filter.turn_shift(-45, 1);
    EXPECT_SPEAKER(200, 2750);
    set_view(bench, true);
    TEST_ASSERT_EQUAL_STRING("", set_commands().c_str());
    set_view(bench, false);  // Now it fits
    TEST_ASSERT_EQUAL_STRING("SH11;", set_commands().c_str());
    TEST_ASSERT_TRUE(bench.radio.values() == kVoiceView);
    EXPECT_SPEAKER(200, 2750);
}

void test_a_radio_filter_wider_than_a_voice_has_no_view_to_change() {
    for (const bool wide : {true, false}) {
        Bench bench;
        bench.inputs.wide_view = wide;
        const Values own = {.sh = 12, .sl = 3};  // 200 to 4000
        bench.radio.values() = own;
        bench.switch_on();
        TEST_ASSERT_TRUE(bench.radio.values() == kWideView);
        TEST_ASSERT_EQUAL_INT(ListeningState::kWidest, opened(bench.filter));
        set_view(bench, !wide);
        TEST_ASSERT_EQUAL_STRING("", set_commands().c_str());
        EXPECT_SPEAKER(200, 4000);
        bench.switch_off();
        TEST_ASSERT_TRUE(bench.radio.values() == own);
    }
}

void test_a_change_of_the_view_elsewhere_or_on_the_air() {
    Bench bench;
    bench.switch_on();
    bench.radio.mode = kCw;
    bench.run(3000);
    set_view(bench, true);
    TEST_ASSERT_TRUE(s_sent.empty());
    bench.radio.mode = kUsb;
    bench.run(3000);
    TEST_ASSERT_TRUE(bench.radio.values() == kWideView);

    bench.inputs.may_change = false;
    set_view(bench, false);
    TEST_ASSERT_TRUE(s_sent.empty());
    bench.inputs.may_change = true;
    bench.run(3000);
    TEST_ASSERT_EQUAL_STRING("SH11;", set_commands().c_str());
    bench.switch_off();
    TEST_ASSERT_TRUE(bench.radio.values() == kOwn);
}

void test_a_restart_while_opened_with_either_view() {
    for (const bool before : {true, false}) {
        for (const bool after : {true, false}) {
            ListeningState saved;
            Radio radio;
            {
                Bench bench;
                bench.inputs.wide_view = before;
                bench.switch_on();
                saved = bench.filter.state();
                radio = bench.radio;
            }
            {
                Bench bench(saved);  // Still on
                bench.inputs.wide_view = after;
                bench.radio = radio;
                bench.run(3000);
                EXPECT_SPEAKER(200, 2800);
                TEST_ASSERT_TRUE(bench.radio.values() == (after ? kWideView : kVoiceView));
                bench.switch_off();
                TEST_ASSERT_TRUE(bench.radio.values() == kOwn);
                TEST_ASSERT_FALSE(any_opened(bench.filter));
            }
            {  // Switched off elsewhere before the restart: the radio is still open here
                Bench first;
                first.inputs.wide_view = before;
                first.switch_on();
                first.radio.mode = kCw;
                first.run(3000);
                first.switch_off();
                Bench bench(first.filter.state());
                bench.inputs.wide_view = after;
                bench.radio = first.radio;
                bench.radio.mode = kUsb;
                bench.run(3000);
                TEST_ASSERT_TRUE(bench.radio.values() == kOwn);
                TEST_ASSERT_FALSE(any_opened(bench.filter));
            }
        }
    }
}

// As a display without the setting has stored it
void test_a_state_from_before_the_wide_view() {
    for (const bool on : {true, false}) {
        ListeningState saved;
        saved.places[0] = {.low_hz = 200, .high_hz = 2800, .opened = ListeningState::kForVoice};
        saved.on = on;
        Bench bench(saved);
        bench.inputs.wide_view = true;
        bench.radio.values() = kVoiceView;
        bench.run(3000);
        if (on) {
            TEST_ASSERT_TRUE(bench.radio.values() == kWideView);
            bench.switch_off();
        }
        TEST_ASSERT_TRUE(bench.radio.values() == kOwn);
        TEST_ASSERT_FALSE(any_opened(bench.filter));
    }
    static_assert(ListeningState::kForVoice == 2 && ListeningState::kForWideView == 3);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_on_and_off_give_back_the_same_filter);
    RUN_TEST(test_the_speaker_has_its_filter_before_the_radio_is_opened);
    RUN_TEST(test_the_speaker_goes_off_without_an_answer_after_a_second);
    RUN_TEST(test_it_is_offered_where_the_mode_has_it);
    RUN_TEST(test_in_fm_the_speaker_has_no_filter);
    RUN_TEST(test_each_mode_and_each_of_a_and_b_has_its_place);
    RUN_TEST(test_off_elsewhere_gives_back_when_the_place_is_entered);
    RUN_TEST(test_a_filter_the_operator_has_set_is_not_given_back_over);
    RUN_TEST(test_a_place_left_before_it_has_settled_is_not_touched);
    RUN_TEST(test_a_new_mode_in_every_order);
    RUN_TEST(test_data_in_every_order);
    RUN_TEST(test_after_a_restart_it_goes_on);
    RUN_TEST(test_after_a_restart_while_off_the_radio_gets_its_filter_back);
    RUN_TEST(test_the_link_lost_while_the_radio_is_opened);
    RUN_TEST(test_the_link_lost_while_the_filter_is_given_back);
    RUN_TEST(test_the_call_ends);
    RUN_TEST(test_nothing_is_done_on_the_air_or_locked);
    RUN_TEST(test_on_the_air_in_the_middle);
    RUN_TEST(test_a_filter_set_elsewhere_is_left_alone);
    RUN_TEST(test_nothing_is_sent_while_nothing_changes);
    RUN_TEST(test_at_most_ten_messages_a_second_and_a_full_queue);
    RUN_TEST(test_the_knob_with_cuts);
    RUN_TEST(test_a_filter_wider_than_a_voice_stays_so);
    RUN_TEST(test_the_knob_in_cw);
    RUN_TEST(test_the_knob_with_width_and_shift_and_in_fsk);
    RUN_TEST(test_the_knob_held);
    RUN_TEST(test_no_change_while_it_is_off_or_not_yet_taken);
    RUN_TEST(test_off_after_a_change_gives_the_nearest_steps);
    RUN_TEST(test_a_finger_pulls_the_listening_filter);
    RUN_TEST(test_a_finger_on_width_and_shift);
    RUN_TEST(test_width_down_from_a_cut_filter_keeps_the_center);
    RUN_TEST(test_width_to_the_end_and_back_keeps_the_center);
    RUN_TEST(test_a_finger_on_the_width_of_a_cut_filter);
    RUN_TEST(test_shift_from_a_cut_filter_does_not_jump);
    RUN_TEST(test_a_finger_on_the_shift_of_a_cut_filter);
    RUN_TEST(test_off_gives_a_cut_filter_back_as_it_is_wanted);
    RUN_TEST(test_fsk_and_width_and_shift_near_the_ends);
    RUN_TEST(test_a_filter_below_0_is_kept_over_a_restart);
    RUN_TEST(test_the_view_of_ssb_is_5000_unless_set_otherwise);
    RUN_TEST(test_the_view_does_not_touch_the_other_modes);
    RUN_TEST(test_a_change_of_the_view_opens_the_radio_anew);
    RUN_TEST(test_a_change_of_the_view_keeps_what_the_operator_has_set);
    RUN_TEST(test_back_from_the_wide_view_with_a_wide_listening_filter);
    RUN_TEST(test_a_radio_filter_wider_than_a_voice_has_no_view_to_change);
    RUN_TEST(test_a_change_of_the_view_elsewhere_or_on_the_air);
    RUN_TEST(test_a_restart_while_opened_with_either_view);
    RUN_TEST(test_a_state_from_before_the_wide_view);
    return UNITY_END();
}
