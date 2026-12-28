// OpenRRC's keyer through the wrapper, in simulated milliseconds, at 20 wpm: a dot is 60 ms
#include <string>
#include <vector>

#include "keyer.h"
#include "unity.h"

using rrc::Contacts;
using rrc::Keyer;

namespace {

constexpr uint32_t kDot = 60;
constexpr uint32_t kDash = 180;

struct Element {
    uint32_t start = 0;
    uint32_t end = 0;
};

class Recorder : public rrc::KeyerOutput {
public:
    explicit Recorder(const Keyer &keyer) : keyer_(keyer) {}

    void tone_start(uint16_t hz, uint8_t db, uint16_t) override {
        TEST_ASSERT_EQUAL_UINT8(12, db);
        elements.push_back({keyer_.now_ms(), 0});
        pitches.push_back(hz);
    }
    void tone_release(uint16_t release_ms) override {
        TEST_ASSERT_TRUE(release_ms == 5 || release_ms == 0);  // The fade-out of the tone, or none at a release()
        elements.back().end = keyer_.now_ms();
    }
    void key_event(bool down, uint32_t, const rrc::KeyEventWire &wire) override {
        down ? ++downs : ++ups;
        delays.push_back(wire[5]);  // The key delay the radio unit is to use
    }

    std::string code() const {
        std::string text;
        for (const Element &element : elements) {
            text += element.end - element.start == kDot ? '.' : element.end - element.start == kDash ? '-' : '?';
        }
        return text;
    }

    std::vector<Element> elements;
    std::vector<uint16_t> pitches;  // Of each element's sidetone
    std::vector<uint8_t> delays;    // Of each key event
    uint32_t downs = 0;
    uint32_t ups = 0;

private:
    const Keyer &keyer_;
};

struct Bench {
    Keyer keyer;
    Recorder out{keyer};

    // Starts with one millisecond of open contacts, without which a closed one does not count
    explicit Bench(const rrc::KeyerSettings &settings = {}) {
        TEST_ASSERT_TRUE(keyer.init(settings, out));
        keyer.tick({}, ++now_ms);
    }

    void run(uint32_t ms, const Contacts &contacts = {}) {
        for (uint32_t i = 0; i < ms; ++i) {
            keyer.tick(contacts, ++now_ms);
        }
    }

    uint32_t now_ms = 0;
};

constexpr Contacts kDotPaddle{.dot = true};
constexpr Contacts kDashPaddle{.dash = true};
constexpr Contacts kSqueeze{.dot = true, .dash = true};
constexpr Contacts kStraight{.straight = true};

void assert_gaps(const Recorder &out, uint32_t gap) {
    for (size_t i = 1; i < out.elements.size(); ++i) {
        TEST_ASSERT_EQUAL_UINT32(gap, out.elements[i].start - out.elements[i - 1].end);
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

static void held_dot_paddle_gives_dots_of_60_ms() {
    Bench bench;
    bench.run(10);
    bench.run(500, kDotPaddle);
    bench.run(300);
    TEST_ASSERT_EQUAL_STRING("...", bench.out.code().substr(0, 3).c_str());
    TEST_ASSERT_EQUAL_UINT32(12, bench.out.elements[0].start);  // In the tick that saw the contact
    assert_gaps(bench.out, kDot);
    TEST_ASSERT_EQUAL_UINT32(bench.out.elements.size(), bench.out.downs);
    TEST_ASSERT_EQUAL_UINT32(bench.out.downs, bench.out.ups);
}

static void held_dash_paddle_gives_dashes_of_180_ms() {
    Bench bench;
    bench.run(600, kDashPaddle);
    bench.run(400);
    TEST_ASSERT_EQUAL_STRING("---", bench.out.code().c_str());
    assert_gaps(bench.out, kDot);
}

static void a_tap_gives_one_whole_element() {
    Bench bench;
    bench.run(3, kDotPaddle);
    bench.run(500);
    TEST_ASSERT_EQUAL_STRING(".", bench.out.code().c_str());
}

static void squeeze_alternates_and_mode_b_completes() {
    Bench bench;
    // Released during the second element, a dot
    bench.run(kDash + kDot + 30, kSqueeze);
    bench.run(1000);
    TEST_ASSERT_EQUAL_STRING("-.-", bench.out.code().c_str());
    assert_gaps(bench.out, kDot);
}

static void squeeze_released_during_a_dash_adds_a_dot() {
    Bench bench;
    bench.run(90, kSqueeze);
    bench.run(1000);
    TEST_ASSERT_EQUAL_STRING("-.", bench.out.code().c_str());
}

static void dot_pressed_during_a_dash_is_remembered() {
    Bench bench;
    bench.run(50, kDashPaddle);
    bench.run(30, kSqueeze);
    bench.run(1000);
    TEST_ASSERT_EQUAL_STRING("-.", bench.out.code().c_str());
}

// The timing the self test uses: released 9.5 dots after the dot paddle closed, in the second dash
static void squeeze_released_in_the_second_dash_gives_five_elements() {
    Bench bench;
    bench.run(kDot / 3, kDotPaddle);
    bench.run(kDot * 19 / 2 - kDot / 3, kSqueeze);
    bench.run(1000);
    TEST_ASSERT_EQUAL_STRING(".-.-.", bench.out.code().c_str());
}

// Also the self test's: released in the middle of the last element
static void held_paddles_give_the_expected_number_of_elements() {
    Bench dots;
    dots.run(24 * 2 * kDot + kDot / 2, kDotPaddle);
    dots.run(1000);
    TEST_ASSERT_EQUAL_size_t(25, dots.out.elements.size());
    Bench dashes;
    dashes.run(12 * 4 * kDot + 3 * kDot / 2, kDashPaddle);
    dashes.run(1000);
    TEST_ASSERT_EQUAL_size_t(13, dashes.out.elements.size());
}

static void at_rest_only_after_the_tail() {
    Bench bench;
    TEST_ASSERT_TRUE(bench.keyer.at_rest());
    bench.run(3, kDotPaddle);
    bench.run(kDot + 2 * kDot);  // Element and gap done, the tail still counts
    TEST_ASSERT_FALSE(bench.keyer.at_rest());
    bench.run(2 * kDot);
    TEST_ASSERT_TRUE(bench.keyer.at_rest());
}

static void paddles_can_be_swapped() {
    Bench bench({.paddle_reverse = true});
    bench.run(3, kDotPaddle);
    bench.run(500);
    TEST_ASSERT_EQUAL_STRING("-", bench.out.code().c_str());
}

static void straight_key_follows_the_contact() {
    Bench bench;
    bench.run(10);
    bench.run(37, kStraight);
    bench.run(100);
    TEST_ASSERT_EQUAL_size_t(1, bench.out.elements.size());
    TEST_ASSERT_EQUAL_UINT32(12, bench.out.elements[0].start);
    TEST_ASSERT_EQUAL_UINT32(37, bench.out.elements[0].end - bench.out.elements[0].start);
}

// Bounce longer than ContactDebounce::kHoldMs is not caught
static void bounce_of_a_straight_key_is_one_element() {
    Bench bench;
    for (int i = 0; i < 2; ++i) {
        bench.run(1, kStraight);
        bench.run(1);
    }
    bench.run(100, kStraight);
    bench.run(100);
    TEST_ASSERT_EQUAL_size_t(1, bench.out.elements.size());
}

static void ptt_does_nothing_yet() {
    Bench bench;
    bench.run(100, {.ptt = true});
    TEST_ASSERT_EQUAL_size_t(0, bench.out.elements.size());
}

// Settings that change while the paddle is held: dots of 60 ms at 20 wpm, of 40 ms at 30 wpm
static void a_new_speed_and_pitch_hold_from_the_next_element() {
    Bench bench;
    bench.run(10);
    bench.run(2 * kDot + 30, kDotPaddle);  // In the second dot
    bench.keyer.configure({.speed_wpm = 30, .sidetone_hz = 500});
    bench.run(400, kDotPaddle);
    bench.run(500);
    const std::vector<Element> &elements = bench.out.elements;
    TEST_ASSERT_TRUE(elements.size() >= 5);
    TEST_ASSERT_EQUAL_UINT32(bench.out.downs, bench.out.ups);
    for (size_t i = 0; i < elements.size(); ++i) {
        TEST_ASSERT_EQUAL_UINT32(i < 2 ? kDot : 40, elements[i].end - elements[i].start);
        TEST_ASSERT_EQUAL_UINT16(i < 2 ? 600 : 500, bench.out.pitches[i]);
    }
    TEST_ASSERT_EQUAL_UINT32(kDot, elements[2].start - elements[1].end);  // The gap of the element before the change
    TEST_ASSERT_EQUAL_UINT32(40, elements[3].start - elements[2].end);
}

// The keyer notes a held paddle at the end of the gap: that element is still sent as noted
static void swapped_paddles_hold_once_the_noted_element_is_sent() {
    Bench bench;
    bench.run(10);
    bench.run(30, kDotPaddle);
    bench.keyer.configure({.paddle_reverse = true});
    bench.run(200, kDotPaddle);
    bench.run(600);
    TEST_ASSERT_EQUAL_STRING("..-", bench.out.code().c_str());
}

static void a_new_key_delay_waits_until_the_keyer_was_at_rest() {
    Bench bench;
    bench.run(10);
    bench.run(30, kDotPaddle);
    bench.keyer.configure({.key_delay_ms = 120});
    bench.run(300, kDotPaddle);
    bench.run(600);
    const size_t string = bench.out.delays.size();
    TEST_ASSERT_TRUE(string >= 4);
    for (const uint8_t delay : bench.out.delays) {
        TEST_ASSERT_EQUAL_UINT8(50, delay);
    }
    bench.run(3, kDotPaddle);
    bench.run(500);
    TEST_ASSERT_EQUAL_size_t(string + 2, bench.out.delays.size());
    TEST_ASSERT_EQUAL_UINT8(120, bench.out.delays[string]);
}

static void settings_at_rest_hold_for_the_first_element() {
    Bench bench;
    bench.run(500);
    bench.keyer.configure({.speed_wpm = 30, .key_delay_ms = 200});
    bench.run(3, kDotPaddle);
    bench.run(500);
    TEST_ASSERT_EQUAL_size_t(1, bench.out.elements.size());
    TEST_ASSERT_EQUAL_UINT32(40, bench.out.elements[0].end - bench.out.elements[0].start);
    TEST_ASSERT_EQUAL_UINT8(200, bench.out.delays[0]);
}

static void a_held_straight_key_stays_down_through_a_change() {
    Bench bench;
    bench.run(10);
    bench.run(100, kStraight);
    bench.keyer.configure({.speed_wpm = 40, .sidetone_hz = 900, .paddle_reverse = true});
    bench.run(100, kStraight);
    bench.run(100);
    TEST_ASSERT_EQUAL_size_t(1, bench.out.elements.size());
    TEST_ASSERT_EQUAL_UINT32(200, bench.out.elements[0].end - bench.out.elements[0].start);
    TEST_ASSERT_EQUAL_UINT32(1, bench.out.downs);
    TEST_ASSERT_EQUAL_UINT32(1, bench.out.ups);
}

// A release starts OpenRRC's keyer over, which forgets the delay until a tick at rest
static void the_key_delay_holds_right_after_a_release() {
    Bench bench;
    bench.run(10);
    bench.keyer.release();
    bench.run(3, kDotPaddle);
    bench.run(500);
    TEST_ASSERT_EQUAL_size_t(2, bench.out.delays.size());
    TEST_ASSERT_EQUAL_UINT8(50, bench.out.delays[0]);
}

constexpr rrc::KeyerSettings kStraightJack{.straight_key = true};

static void in_straight_mode_dot_is_a_straight_key_and_dash_is_ignored() {
    Bench bench(kStraightJack);
    bench.run(200, kDotPaddle);
    bench.run(100);
    bench.run(300, kDashPaddle);
    bench.run(100);
    TEST_ASSERT_EQUAL_size_t(1, bench.out.elements.size());
    TEST_ASSERT_EQUAL_UINT32(200, bench.out.elements[0].end - bench.out.elements[0].start);
    TEST_ASSERT_EQUAL_UINT32(1, bench.out.downs);
    TEST_ASSERT_EQUAL_UINT32(1, bench.out.ups);
}

static void the_separate_straight_key_works_in_both_modes() {
    for (const bool straight : {false, true}) {
        Bench bench({.straight_key = straight});
        bench.run(150, kStraight);
        bench.run(100);
        TEST_ASSERT_EQUAL_size_t(1, bench.out.elements.size());
        TEST_ASSERT_EQUAL_UINT32(150, bench.out.elements[0].end - bench.out.elements[0].start);
    }
}

static void a_change_of_the_jack_ends_what_is_keyed() {
    for (const bool to_straight : {true, false}) {
        Bench bench({.straight_key = !to_straight});
        bench.run(30, kDotPaddle);
        TEST_ASSERT_TRUE(bench.keyer.configure({.straight_key = to_straight}));
        TEST_ASSERT_EQUAL_UINT32(bench.now_ms, bench.out.elements.at(0).end);
        TEST_ASSERT_EQUAL_UINT32(1, bench.out.ups);
        bench.run(500, kDotPaddle);  // Still held: it must open first
        TEST_ASSERT_EQUAL_size_t(1, bench.out.elements.size());
        bench.run(10);
        bench.run(30, kDotPaddle);
        bench.run(300);
        TEST_ASSERT_EQUAL_size_t(2, bench.out.elements.size());
    }
}

static void the_same_jack_again_changes_nothing() {
    Bench bench(kStraightJack);
    bench.run(50, kDotPaddle);
    TEST_ASSERT_FALSE(bench.keyer.configure({.speed_wpm = 30, .straight_key = true}));
    bench.run(50, kDotPaddle);
    bench.run(100);
    TEST_ASSERT_EQUAL_size_t(1, bench.out.elements.size());
    TEST_ASSERT_EQUAL_UINT32(100, bench.out.elements[0].end - bench.out.elements[0].start);
}

// The mono plug of a straight key closes DASH all the time
static void a_mono_plug_sends_no_dashes_after_a_change_to_paddle() {
    Bench bench(kStraightJack);
    bench.run(100, kDashPaddle);
    TEST_ASSERT_TRUE(bench.keyer.configure({}));
    bench.run(2000, kDashPaddle);
    TEST_ASSERT_EQUAL_size_t(0, bench.out.elements.size());
    TEST_ASSERT_EQUAL_UINT32(0, bench.out.downs);
    bench.run(10);  // The plug is out
    bench.run(30, kDashPaddle);
    bench.run(500);
    TEST_ASSERT_EQUAL_STRING("-", bench.out.code().c_str());
}

// Also a contact that the keyer last saw open: it must be seen open anew
static void after_a_change_a_contact_counts_only_once_seen_open() {
    Bench bench(kStraightJack);
    bench.run(10);
    TEST_ASSERT_TRUE(bench.keyer.configure({}));
    bench.run(500, kDotPaddle);
    TEST_ASSERT_EQUAL_size_t(0, bench.out.elements.size());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(in_straight_mode_dot_is_a_straight_key_and_dash_is_ignored);
    RUN_TEST(the_separate_straight_key_works_in_both_modes);
    RUN_TEST(a_change_of_the_jack_ends_what_is_keyed);
    RUN_TEST(the_same_jack_again_changes_nothing);
    RUN_TEST(a_mono_plug_sends_no_dashes_after_a_change_to_paddle);
    RUN_TEST(after_a_change_a_contact_counts_only_once_seen_open);
    RUN_TEST(held_dot_paddle_gives_dots_of_60_ms);
    RUN_TEST(held_dash_paddle_gives_dashes_of_180_ms);
    RUN_TEST(a_tap_gives_one_whole_element);
    RUN_TEST(squeeze_alternates_and_mode_b_completes);
    RUN_TEST(squeeze_released_during_a_dash_adds_a_dot);
    RUN_TEST(dot_pressed_during_a_dash_is_remembered);
    RUN_TEST(squeeze_released_in_the_second_dash_gives_five_elements);
    RUN_TEST(held_paddles_give_the_expected_number_of_elements);
    RUN_TEST(at_rest_only_after_the_tail);
    RUN_TEST(paddles_can_be_swapped);
    RUN_TEST(straight_key_follows_the_contact);
    RUN_TEST(bounce_of_a_straight_key_is_one_element);
    RUN_TEST(ptt_does_nothing_yet);
    RUN_TEST(a_new_speed_and_pitch_hold_from_the_next_element);
    RUN_TEST(swapped_paddles_hold_once_the_noted_element_is_sent);
    RUN_TEST(a_new_key_delay_waits_until_the_keyer_was_at_rest);
    RUN_TEST(settings_at_rest_hold_for_the_first_element);
    RUN_TEST(a_held_straight_key_stays_down_through_a_change);
    RUN_TEST(the_key_delay_holds_right_after_a_release);
    return UNITY_END();
}
