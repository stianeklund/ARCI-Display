// The start check between a fake of the contacts with their interrupts and of the one-shot timer. Time is in
// microseconds.
#include "start_check.h"
#include "unity.h"

using rrc::KeyLine;
using rrc::line_bit;
using rrc::StartCheck;

namespace {

constexpr int64_t kMs = 1000;
constexpr uint8_t kPtt = rrc::kPttContactBit;
constexpr uint8_t kDot = line_bit(KeyLine::kDot);
constexpr uint8_t kDash = line_bit(KeyLine::kDash);
constexpr uint8_t kStraight = line_bit(KeyLine::kStraight);

class Board : public rrc::StartPins {
public:
    explicit Board(uint8_t closed_at_start = 0, bool straight_key = false) : closed_(closed_at_start) {
        after(check.start(now_us, straight_key));
    }

    uint8_t closed() override { return closed_; }
    void arm(uint8_t contacts) override { armed_ |= contacts; }

    void set(uint8_t contact, bool is_closed) {
        const uint8_t before = closed_;
        closed_ = is_closed ? closed_ | contact : closed_ & static_cast<uint8_t>(~contact);
        if (closed_ != before) {
            interrupt(contact);
        }
    }

    // The interrupt fires if the contact is armed, and is then off. The engine runs at once
    void interrupt(uint8_t contact) {
        if ((armed_ & contact) != 0) {
            armed_ &= static_cast<uint8_t>(~contact);
            ++interrupts;
            after(check.wake(now_us, contact));
        }
    }

    void advance(int64_t us) {
        const int64_t end_us = now_us + us;
        while (due_us_ != 0 && due_us_ <= end_us) {
            now_us = due_us_;
            ++timer_wakes;
            after(check.wake(now_us, 0));
        }
        now_us = end_us;
    }

    bool timer_on() const { return due_us_ != 0; }

    int64_t now_us = 0;
    uint32_t timer_wakes = 0;
    uint32_t interrupts = 0;
    uint32_t reports = 0;
    uint8_t reported = 0;
    StartCheck check{*this};

private:
    void after(const StartCheck::Result &result) {
        if (result.blocked != 0) {
            ++reports;
            reported = result.blocked;
        }
        due_us_ = result.wait_us != 0 ? now_us + result.wait_us : 0;
    }

    uint8_t closed_ = 0;
    uint8_t armed_ = 0;
    int64_t due_us_ = 0;
};

}  // namespace

void setUp() {}
void tearDown() {}

static void open_contacts_pass_after_the_settle_time_and_50_ms() {
    Board board;
    board.advance(55 * kMs - 1);
    TEST_ASSERT_FALSE(board.check.passed());
    board.advance(1);
    TEST_ASSERT_TRUE(board.check.passed());
    TEST_ASSERT_FALSE(board.timer_on());
    board.advance(10'000 * kMs);
    TEST_ASSERT_EQUAL_UINT32(2, board.timer_wakes);  // None after it passed
    TEST_ASSERT_EQUAL_UINT32(0, board.reports);
}

static void each_contact_closed_at_start_holds_it_until_open_for_50_ms() {
    for (const uint8_t contact : {kPtt, kDot, kDash, kStraight}) {
        Board board(contact);
        board.advance(10'000 * kMs);
        TEST_ASSERT_FALSE(board.check.passed());
        TEST_ASSERT_FALSE(board.timer_on());  // Nothing polls a held contact
        TEST_ASSERT_EQUAL_UINT32(1, board.reports);
        TEST_ASSERT_EQUAL_UINT8(contact, board.reported);
        board.set(contact, false);
        board.advance(55 * kMs - 1);
        TEST_ASSERT_FALSE(board.check.passed());
        board.advance(1);
        TEST_ASSERT_TRUE(board.check.passed());
        TEST_ASSERT_EQUAL_UINT32(1, board.reports);
    }
}

static void a_bounce_at_49_ms_starts_the_50_ms_again() {
    Board board;
    board.advance((5 + 49) * kMs);
    board.set(kDot, true);
    board.advance(200);
    board.set(kDot, false);
    board.advance(55 * kMs - 200 - 1);
    TEST_ASSERT_FALSE(board.check.passed());
    board.advance(1);
    TEST_ASSERT_TRUE(board.check.passed());
}

static void a_spike_that_reads_open_starts_the_50_ms_again() {
    Board board;
    board.advance(30 * kMs);
    board.interrupt(kPtt);
    board.advance(30 * kMs);
    TEST_ASSERT_FALSE(board.check.passed());
    board.advance(25 * kMs);
    TEST_ASSERT_TRUE(board.check.passed());
}

static void steady_noise_interrupts_once_in_a_settle_time_and_never_passes() {
    Board board;
    for (int i = 0; i < 20'000; ++i) {  // Two seconds
        board.interrupt(kDot);
        board.advance(100);
    }
    TEST_ASSERT_FALSE(board.check.passed());
    TEST_ASSERT_TRUE(board.interrupts <= 400);
    TEST_ASSERT_EQUAL_UINT32(1, board.reports);
    TEST_ASSERT_EQUAL_UINT8(kDot, board.reported);
}

static void the_report_names_every_closed_contact() {
    Board board(kPtt | kDash);
    board.advance(2000 * kMs);
    TEST_ASSERT_EQUAL_UINT32(1, board.reports);
    TEST_ASSERT_EQUAL_UINT8(kPtt | kDash, board.reported);
}

static void with_a_straight_key_in_the_jack_dash_is_not_asked() {
    Board board(kDash, true);
    board.advance(55 * kMs);
    TEST_ASSERT_TRUE(board.check.passed());
    for (const uint8_t contact : {kPtt, kDot, kStraight}) {
        Board held(static_cast<uint8_t>(kDash | contact), true);
        held.advance(2000 * kMs);
        TEST_ASSERT_FALSE(held.check.passed());
        TEST_ASSERT_EQUAL_UINT8(contact, held.reported);
    }
}

// The setting changed before the check passed: it starts over with the other contacts
static void a_change_of_the_jack_before_it_passed() {
    Board board(kDash);
    board.advance(100 * kMs);
    TEST_ASSERT_FALSE(board.check.passed());
    TEST_ASSERT_TRUE(board.check.start(board.now_us, true).wait_us > 0);
    board.now_us += 5 * kMs;
    TEST_ASSERT_TRUE(board.check.wake(board.now_us, 0).wait_us > 0);
    board.now_us += 50 * kMs;
    board.check.wake(board.now_us, 0);
    TEST_ASSERT_TRUE(board.check.passed());
}

static void once_passed_it_stays_passed() {
    Board board;
    board.advance(100 * kMs);
    board.set(kDash, true);
    board.check.wake(board.now_us, kDash);
    board.check.start(board.now_us, false);
    TEST_ASSERT_TRUE(board.check.passed());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(open_contacts_pass_after_the_settle_time_and_50_ms);
    RUN_TEST(each_contact_closed_at_start_holds_it_until_open_for_50_ms);
    RUN_TEST(a_bounce_at_49_ms_starts_the_50_ms_again);
    RUN_TEST(a_spike_that_reads_open_starts_the_50_ms_again);
    RUN_TEST(steady_noise_interrupts_once_in_a_settle_time_and_never_passes);
    RUN_TEST(the_report_names_every_closed_contact);
    RUN_TEST(with_a_straight_key_in_the_jack_dash_is_not_asked);
    RUN_TEST(a_change_of_the_jack_before_it_passed);
    RUN_TEST(once_passed_it_stays_passed);
    return UNITY_END();
}
