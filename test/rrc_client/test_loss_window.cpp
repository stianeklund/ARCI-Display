#include <initializer_list>

#include "loss_window.h"
#include "unity.h"

using rrc::LossWindow;
using rrc::ReceiveStats;

void setUp() {}
void tearDown() {}

namespace {

// Counters that run on, and a window that sees them
struct Stream {
    LossWindow window;
    ReceiveStats counts;
    uint32_t now_ms = 1000;

    std::optional<uint16_t> see(bool in_call = true) { return window.update(counts, in_call, now_ms); }

    // One second of 50 packets, of which `lost` do not arrive
    std::optional<uint16_t> second(uint32_t lost = 0) {
        std::optional<uint16_t> loss;
        for (int tick = 0; tick < 10; ++tick) {
            now_ms += 100;
            counts.frames += tick == 0 ? 5 - lost : 5;
            counts.lost += tick == 0 ? lost : 0;
            loss = see();
        }
        return loss;
    }
};

void expect(uint16_t permille, std::optional<uint16_t> loss) {
    TEST_ASSERT_TRUE(loss.has_value());
    TEST_ASSERT_EQUAL(permille, *loss);
}

// The counters as they are after `sent` packets of which `missing` were lost
std::optional<uint16_t> of(uint32_t sent, uint32_t missing) {
    Stream stream;
    stream.see();
    stream.counts = {.frames = sent - missing, .lost = missing};
    stream.now_ms += 100;
    return stream.see();
}

void there_is_no_number_below_200_packets() {
    TEST_ASSERT_FALSE(of(199, 0).has_value());
    TEST_ASSERT_FALSE(of(199, 199).has_value());
    expect(0, of(200, 0));
    expect(1000, of(200, 200));
}

void the_number_is_in_tenths_of_a_percent() {
    expect(3, of(1000, 3));
    expect(100, of(1000, 100));
    expect(5, of(2000, 9));
    expect(1, of(100000, 1));  // Anything lost shows
}

void late_packets_are_missing_once() {
    Stream stream;
    stream.see();
    stream.counts = {.frames = 990, .lost = 10};
    stream.now_ms += 100;
    expect(10, stream.see());
    // Four of them arrive after all
    stream.counts = {.frames = 994, .lost = 6, .late = 4};
    stream.now_ms += 100;
    expect(10, stream.see());
}

void lost_can_go_down_below_the_start_of_the_window() {
    Stream stream;
    stream.counts = {.frames = 500, .lost = 20};
    stream.see();
    stream.counts = {.frames = 1003, .lost = 17, .late = 3};
    stream.now_ms += 100;
    expect(0, stream.see());
    stream.counts = {.frames = 1010, .lost = 10};
    stream.now_ms += 100;
    expect(0, stream.see());  // Never below 0
}

void never_above_all() {
    Stream stream;
    stream.see();
    stream.counts = {.frames = 300, .late = 900};
    stream.now_ms += 100;
    expect(1000, stream.see());
}

void the_counters_may_wrap() {
    Stream stream;
    stream.counts = {.frames = UINT32_MAX - 100, .lost = UINT32_MAX - 1, .late = UINT32_MAX};
    stream.see();
    stream.counts = {.frames = 889, .lost = 8, .late = UINT32_MAX};
    stream.now_ms = 1100;
    expect(10, stream.see());
}

void the_clock_may_wrap() {
    Stream stream;
    stream.now_ms = UINT32_MAX - 3000;
    stream.see();
    for (int i = 0; i < 9; ++i) {
        stream.second();
    }
    expect(2, stream.second(1));
}

void a_loss_leaves_after_a_minute() {
    Stream stream;
    stream.see();
    expect(100, [&] {
        std::optional<uint16_t> loss;
        for (int i = 0; i < 4; ++i) {
            loss = stream.second(5);
        }
        return loss;
    }());
    std::optional<uint16_t> loss;
    for (int i = 4; i < 55; ++i) {
        loss = stream.second();
        TEST_ASSERT_TRUE(loss.has_value() && *loss > 0);
    }
    for (int i = 55; i < 65; ++i) {
        loss = stream.second();
    }
    expect(0, loss);
}

void muted_there_is_no_number() {
    Stream stream;
    stream.see();
    for (int i = 0; i < 10; ++i) {
        stream.second();
    }
    std::optional<uint16_t> loss;
    for (int i = 0; i < 70; ++i) {
        stream.now_ms += 1000;
        stream.counts.frames += 1;
        loss = stream.see();
    }
    TEST_ASSERT_FALSE(loss.has_value());
}

void out_of_a_call_it_starts_empty() {
    Stream stream;
    stream.see();
    for (int i = 0; i < 10; ++i) {
        stream.second(5);
    }
    TEST_ASSERT_FALSE(stream.see(false).has_value());
    stream.now_ms += 100;
    TEST_ASSERT_FALSE(stream.see().has_value());
    for (int i = 0; i < 3; ++i) {
        TEST_ASSERT_FALSE(stream.second().has_value());
    }
    expect(0, stream.second());
}

void after_a_long_pause_the_old_counts_are_gone() {
    Stream stream;
    stream.see();
    stream.second(50);
    stream.now_ms += 120000;
    stream.counts.frames += 1000;
    stream.counts.lost += 1000;
    TEST_ASSERT_FALSE(stream.see().has_value());
    for (int i = 0; i < 4; ++i) {
        stream.second();
    }
    expect(0, stream.second());
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(there_is_no_number_below_200_packets);
    RUN_TEST(the_number_is_in_tenths_of_a_percent);
    RUN_TEST(late_packets_are_missing_once);
    RUN_TEST(lost_can_go_down_below_the_start_of_the_window);
    RUN_TEST(never_above_all);
    RUN_TEST(the_counters_may_wrap);
    RUN_TEST(the_clock_may_wrap);
    RUN_TEST(a_loss_leaves_after_a_minute);
    RUN_TEST(muted_there_is_no_number);
    RUN_TEST(out_of_a_call_it_starts_empty);
    RUN_TEST(after_a_long_pause_the_old_counts_are_gone);
    return UNITY_END();
}
