// The runner with OpenRRC's keyer, between a fake of the pins with their interrupts and of the 1 ms timer.
// Time is in microseconds. At 20 wpm a dot is 60 ms.
#include <string>
#include <vector>

#include "keyer_runner.h"
#include "unity.h"

using rrc::Contacts;
using rrc::Keyer;
using rrc::KeyerRunner;
using rrc::KeyLatch;
using rrc::KeyLine;
using rrc::line_bit;

namespace {

constexpr int64_t kMs = 1000;

struct Event {
    bool down = false;
    uint32_t tick_ms = 0;
};

class Recorder : public rrc::KeyerOutput {
public:
    explicit Recorder(const Keyer &keyer) : keyer_(keyer) {}

    void tone_start(uint16_t, uint8_t, uint16_t) override { starts.push_back(keyer_.now_ms()); }
    void tone_release(uint16_t) override { ends.push_back(keyer_.now_ms()); }
    void key_event(bool down, uint32_t tick_ms, const rrc::KeyEventWire &) override { events.push_back({down, tick_ms}); }

    std::string code() const {
        std::string text;
        for (size_t i = 0; i < ends.size(); ++i) {
            const uint32_t ms = ends[i] - starts[i];
            text += ms == 60 ? '.' : ms == 180 ? '-' : '?';
        }
        return text;
    }

    std::vector<uint32_t> starts;
    std::vector<uint32_t> ends;
    std::vector<Event> events;

private:
    const Keyer &keyer_;
};

// The board: contacts, the interrupt of each pin, and the engine task with its timer
class Board : public rrc::KeyPins {
public:
    explicit Board(int64_t start_us = 5 * kMs, Contacts at_start = {}) : now_us(start_us), level_(at_start) {
        TEST_ASSERT_TRUE(keyer.init({}, out));
        after(runner.start(now_us));
    }

    Contacts read() override {
        ++reads;
        const Contacts seen = level_;
        if (reads == change_after_read) {  // An edge that comes while the engine works
            set(KeyLine::kDot, true);
        }
        return seen;
    }

    void arm(KeyLine line) override { armed_ |= line_bit(line); }
    void disarm(KeyLine line) override { armed_ &= static_cast<uint8_t>(~line_bit(line)); }

    // The setting "KEY jack", as Engine::apply_settings() takes it
    void jack(bool straight_key) {
        if (keyer.configure({.straight_key = straight_key})) {
            timer_on = false;
            after(runner.start(now_us));
        }
    }

    // A pulse that is over before the interrupt reads the pin
    void spike(KeyLine line) { interrupt(line, false); }

    // The interrupt fires if the line is armed, and is then off
    void set(KeyLine line, bool closed) {
        bool &level = line == KeyLine::kDot    ? level_.dot
                      : line == KeyLine::kDash ? level_.dash
                                               : level_.straight;
        if (level == closed) {
            return;
        }
        level = closed;
        interrupt(line, closed);
    }

    // One wake-up of the engine task, as Engine::run() does it
    void wake() {
        notified_ = false;
        const KeyLatch::Edges edges = latch_.take();
        after(runner.wake(now_us, edges.lines, edges.closed));
    }

    // Lets time pass, with the engine task running when something wakes it
    void advance(int64_t us) {
        const int64_t end_us = now_us + us;
        while (true) {
            if (notified_) {
                wake();
            }
            if (timer_on && timer_us_ <= end_us) {
                now_us = timer_us_;
                timer_us_ += kMs;
                wake();
                continue;
            }
            now_us = end_us;
            return;
        }
    }

    // A contact closed or opened, and the engine at once awake
    void change(KeyLine line, bool closed) {
        set(line, closed);
        if (notified_) {
            wake();
        }
    }

    int64_t now_us;
    bool timer_on = false;
    uint32_t ticks = 0;
    uint32_t reads = 0;
    uint32_t change_after_read = 0;
    uint32_t interrupts = 0;
    Keyer keyer;
    Recorder out{keyer};
    KeyerRunner runner{keyer, *this};

private:
    void interrupt(KeyLine line, bool reads_closed) {
        if ((armed_ & line_bit(line)) != 0) {
            armed_ &= static_cast<uint8_t>(~line_bit(line));
            latch_.record(line, static_cast<uint32_t>(now_us), reads_closed);
            ++interrupts;
            notified_ = true;
        }
    }

    void after(const rrc::TickSchedule::Due &due) {
        ticks += due.run;
        if (runner.running() != timer_on) {
            timer_on = runner.running();
            timer_us_ = now_us + kMs;
        }
    }

    Contacts level_;
    KeyLatch latch_;
    uint8_t armed_ = 0;
    bool notified_ = false;
    int64_t timer_us_ = 0;
};

}  // namespace

void setUp() {}
void tearDown() {}

static void at_rest_there_are_no_ticks() {
    Board board;
    board.advance(10'000 * kMs);
    TEST_ASSERT_EQUAL_UINT32(1, board.ticks);  // The one at the start
    TEST_ASSERT_FALSE(board.timer_on);
}

static void a_press_from_rest_starts_at_once_and_the_ticks_stop_again() {
    Board board;
    board.advance(10'000 * kMs - board.now_us + 300);
    board.change(KeyLine::kDot, true);
    TEST_ASSERT_EQUAL_size_t(1, board.out.starts.size());  // No time has passed
    TEST_ASSERT_EQUAL_UINT32(10'000, board.out.starts[0]);
    TEST_ASSERT_TRUE(board.timer_on);
    board.advance(30 * kMs);
    board.change(KeyLine::kDot, false);
    board.advance(1000 * kMs);
    TEST_ASSERT_EQUAL_STRING(".", board.out.code().c_str());
    TEST_ASSERT_FALSE(board.timer_on);
    // Element, gap and tail, then a few ticks to see all lines armed
    TEST_ASSERT_UINT32_WITHIN(10, 240, board.ticks);
}

static void a_press_shorter_than_a_tick_gives_one_element() {
    for (const KeyLine line : {KeyLine::kDot, KeyLine::kDash}) {
        Board board;
        board.advance(100 * kMs);
        board.set(line, true);  // Over before the engine runs
        board.now_us += 300;
        board.set(line, false);
        board.advance(1000 * kMs);
        TEST_ASSERT_EQUAL_STRING(line == KeyLine::kDot ? "." : "-", board.out.code().c_str());
        TEST_ASSERT_FALSE(board.timer_on);
    }
}

static void a_press_while_the_engine_was_held_up_is_not_lost() {
    Board board;
    board.change(KeyLine::kDash, true);
    board.advance(20 * kMs);
    board.change(KeyLine::kDash, false);
    board.advance(20 * kMs);
    board.set(KeyLine::kDot, true);  // A dot during the dash, over while the engine cannot run
    board.now_us += 2 * kMs;
    board.set(KeyLine::kDot, false);
    board.now_us += 30 * kMs;
    board.advance(1000 * kMs);
    TEST_ASSERT_EQUAL_STRING("-.", board.out.code().c_str());
}

static void bounce_gives_one_element_and_few_interrupts() {
    Board board;
    board.advance(100 * kMs);
    for (const bool closing : {true, false}) {
        for (int i = 0; i < 9; ++i) {
            board.change(KeyLine::kDot, i % 2 == 0 ? closing : !closing);
            board.advance(300);
        }
        board.advance(30 * kMs);
    }
    board.advance(1000 * kMs);
    TEST_ASSERT_EQUAL_STRING(".", board.out.code().c_str());
    TEST_ASSERT_EQUAL_UINT32(2, board.interrupts);  // One for the press, one for the release
    TEST_ASSERT_FALSE(board.timer_on);
}

static void a_spike_gives_no_element() {
    Board board;
    board.advance(100 * kMs);
    for (const KeyLine line : {KeyLine::kDot, KeyLine::kDash, KeyLine::kStraight}) {
        board.spike(line);
        board.advance(1000 * kMs);
    }
    TEST_ASSERT_EQUAL_size_t(0, board.out.starts.size());
    TEST_ASSERT_FALSE(board.timer_on);
    board.change(KeyLine::kDot, true);  // The line is armed again
    TEST_ASSERT_EQUAL_size_t(1, board.out.starts.size());
}

static void steady_noise_interrupts_only_once_in_the_hold_time() {
    Board board;
    board.advance(100 * kMs);
    for (int i = 0; i < 1000; ++i) {  // A spike every 100 us for 100 ms
        board.spike(KeyLine::kDot);
        board.advance(100);
    }
    TEST_ASSERT_EQUAL_size_t(0, board.out.starts.size());
    TEST_ASSERT_TRUE(board.interrupts <= 20);
}

// The first bounce may be over when the interrupt reads the pin: the ticks then see the contact
static void a_press_after_a_spike_is_seen_by_the_ticks() {
    Board board;
    board.advance(100 * kMs);
    board.spike(KeyLine::kDash);
    board.wake();
    board.advance(300);
    board.set(KeyLine::kDash, true);  // The line is still off
    board.advance(20 * kMs);
    board.change(KeyLine::kDash, false);
    board.advance(1000 * kMs);
    TEST_ASSERT_EQUAL_STRING("-", board.out.code().c_str());
}

static void the_clock_is_right_after_a_long_sleep() {
    Board board;
    const int64_t hour_us = 3'600'000 * kMs;
    board.advance(hour_us - board.now_us + 700);
    board.change(KeyLine::kStraight, true);
    board.advance(37 * kMs);
    board.change(KeyLine::kStraight, false);
    board.advance(1000 * kMs);
    TEST_ASSERT_EQUAL_size_t(2, board.out.events.size());
    TEST_ASSERT_TRUE(board.out.events[0].down);
    TEST_ASSERT_EQUAL_UINT32(3'600'000, board.out.events[0].tick_ms);
    TEST_ASSERT_UINT32_WITHIN(1, 3'600'037, board.out.events[1].tick_ms);
}

static void the_clock_never_runs_backwards_or_ahead() {
    Board board;
    board.advance(100 * kMs);
    uint32_t previous = 0;
    // Presses at every phase of the ms, each right after the keyer came to rest
    for (int i = 0; i < 40; ++i) {
        board.change(KeyLine::kStraight, true);
        board.advance(10 * kMs + 137);
        board.change(KeyLine::kStraight, false);
        while (board.timer_on) {
            board.advance(100);
        }
        for (const Event &event : board.out.events) {
            TEST_ASSERT_TRUE(event.tick_ms >= previous);
            TEST_ASSERT_TRUE(event.tick_ms <= static_cast<uint32_t>(board.now_us / 1000));
            previous = event.tick_ms;
        }
        board.out.events.clear();
    }
    TEST_ASSERT_UINT32_WITHIN(1, static_cast<uint32_t>(board.now_us / 1000), board.keyer.now_ms());
}

static void a_press_as_the_engine_goes_to_rest_is_not_lost() {
    // First count the reads from a tap until the ticks stop
    Board first;
    first.change(KeyLine::kDot, true);
    first.change(KeyLine::kDot, false);
    first.advance(2000 * kMs);
    const uint32_t last_read = first.reads;

    Board board;
    board.change_after_read = last_read;  // The dot closes after the last read before rest
    board.change(KeyLine::kDot, true);
    board.change(KeyLine::kDot, false);
    board.advance(2000 * kMs);
    TEST_ASSERT_TRUE(board.reads > last_read);
    TEST_ASSERT_TRUE(board.out.starts.size() >= 2);  // Held from then on
}

static void a_contact_closed_at_start_is_ignored_until_it_opens() {
    Board board(5 * kMs, {.dash = true});
    board.advance(1000 * kMs);
    TEST_ASSERT_FALSE(board.timer_on);
    TEST_ASSERT_EQUAL_size_t(0, board.out.starts.size());
    board.change(KeyLine::kDash, false);
    board.advance(1000 * kMs);
    TEST_ASSERT_EQUAL_size_t(0, board.out.starts.size());
    board.change(KeyLine::kDash, true);
    TEST_ASSERT_EQUAL_size_t(1, board.out.starts.size());
}

static void a_timer_notification_after_the_stop_does_nothing() {
    Board board;
    board.advance(100 * kMs);
    board.wake();
    TEST_ASSERT_EQUAL_UINT32(1, board.ticks);
    TEST_ASSERT_FALSE(board.timer_on);
}

static void squeeze_through_the_runner_keeps_iambic_b_timing() {
    Board board;
    board.advance(100 * kMs);
    board.change(KeyLine::kDash, true);
    board.change(KeyLine::kDot, true);
    board.advance(270 * kMs);  // In the dot after the first dash
    board.change(KeyLine::kDash, false);
    board.change(KeyLine::kDot, false);
    board.advance(1000 * kMs);
    TEST_ASSERT_EQUAL_STRING("-.-", board.out.code().c_str());
    for (size_t i = 1; i < board.out.starts.size(); ++i) {
        TEST_ASSERT_EQUAL_UINT32(60, board.out.starts[i] - board.out.ends[i - 1]);
    }
}

static void a_short_press_of_a_straight_key_on_dot_is_not_lost() {
    Board board;
    board.jack(true);
    board.advance(100 * kMs);
    board.set(KeyLine::kDot, true);  // Over before the engine runs
    board.now_us += 300;
    board.set(KeyLine::kDot, false);
    board.advance(1000 * kMs);
    TEST_ASSERT_EQUAL_size_t(2, board.out.events.size());
    TEST_ASSERT_FALSE(board.timer_on);
}

static void in_straight_mode_dash_neither_wakes_nor_holds_the_engine_awake() {
    Board board;
    board.advance(100 * kMs);
    board.jack(true);
    board.advance(100 * kMs);
    TEST_ASSERT_FALSE(board.timer_on);
    const uint32_t ticks = board.ticks;
    board.set(KeyLine::kDash, true);
    board.advance(1000 * kMs);
    TEST_ASSERT_EQUAL_UINT32(0, board.interrupts);
    TEST_ASSERT_EQUAL_UINT32(ticks, board.ticks);
    board.change(KeyLine::kDot, true);  // And with DASH closed the ticks still stop after the key
    board.advance(50 * kMs);
    board.change(KeyLine::kDot, false);
    board.advance(1000 * kMs);
    TEST_ASSERT_FALSE(board.timer_on);
    TEST_ASSERT_EQUAL_size_t(1, board.out.starts.size());
}

static void a_mono_plug_and_a_change_to_paddle_send_nothing() {
    Board board(5 * kMs, {.dash = true});
    board.jack(true);
    board.advance(1000 * kMs);
    board.jack(false);
    board.advance(1000 * kMs);
    TEST_ASSERT_EQUAL_size_t(0, board.out.starts.size());
    TEST_ASSERT_EQUAL_size_t(0, board.out.events.size());
    TEST_ASSERT_FALSE(board.timer_on);
    board.change(KeyLine::kDash, false);  // DASH interrupts again
    board.advance(100 * kMs);
    board.change(KeyLine::kDash, true);
    TEST_ASSERT_EQUAL_size_t(1, board.out.starts.size());
}

static void the_first_press_after_a_change_counts() {
    Board board;
    board.advance(100 * kMs);
    board.jack(true);
    board.advance(100 * kMs);
    board.change(KeyLine::kDot, true);
    TEST_ASSERT_EQUAL_size_t(1, board.out.starts.size());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(a_short_press_of_a_straight_key_on_dot_is_not_lost);
    RUN_TEST(in_straight_mode_dash_neither_wakes_nor_holds_the_engine_awake);
    RUN_TEST(a_mono_plug_and_a_change_to_paddle_send_nothing);
    RUN_TEST(the_first_press_after_a_change_counts);
    RUN_TEST(at_rest_there_are_no_ticks);
    RUN_TEST(a_press_from_rest_starts_at_once_and_the_ticks_stop_again);
    RUN_TEST(a_press_shorter_than_a_tick_gives_one_element);
    RUN_TEST(a_press_while_the_engine_was_held_up_is_not_lost);
    RUN_TEST(bounce_gives_one_element_and_few_interrupts);
    RUN_TEST(a_spike_gives_no_element);
    RUN_TEST(steady_noise_interrupts_only_once_in_the_hold_time);
    RUN_TEST(a_press_after_a_spike_is_seen_by_the_ticks);
    RUN_TEST(the_clock_is_right_after_a_long_sleep);
    RUN_TEST(the_clock_never_runs_backwards_or_ahead);
    RUN_TEST(a_press_as_the_engine_goes_to_rest_is_not_lost);
    RUN_TEST(a_contact_closed_at_start_is_ignored_until_it_opens);
    RUN_TEST(a_timer_notification_after_the_stop_does_nothing);
    RUN_TEST(squeeze_through_the_runner_keeps_iambic_b_timing);
    return UNITY_END();
}
