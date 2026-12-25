#include <cstdint>

#include "tx_tracker.h"
#include "unity.h"

namespace {

using radio::Keying;
using radio::TxTracker;

constexpr uint32_t kLimit = TxTracker::kTimeLimitMs;

void test_receives_at_start() {
    TxTracker tx;
    TEST_ASSERT_FALSE(tx.transmitting());
    TEST_ASSERT_FALSE(tx.tune_carrier());
    TEST_ASSERT_FALSE(tx.tuner_active());
    TEST_ASSERT_FALSE(tx.tick(0));
    TEST_ASSERT_FALSE(tx.on_rx());
}

void test_follows_tx_and_rx_and_tells_changes_once() {
    TxTracker tx;
    TEST_ASSERT_TRUE(tx.on_tx(Keying::Normal, 1000));
    TEST_ASSERT_TRUE(tx.transmitting());
    TEST_ASSERT_FALSE(tx.on_tx(Keying::Normal, 1100));
    TEST_ASSERT_TRUE(tx.on_rx());
    TEST_ASSERT_FALSE(tx.transmitting());
    TEST_ASSERT_FALSE(tx.on_rx());
}

void test_follows_the_if_frame_when_tx_or_rx_was_lost() {
    TxTracker tx;
    TEST_ASSERT_TRUE(tx.on_if(true, 1000));
    TEST_ASSERT_TRUE(tx.transmitting());
    TEST_ASSERT_FALSE(tx.on_if(true, 1150));
    TEST_ASSERT_TRUE(tx.on_if(false, 1300));
    TEST_ASSERT_FALSE(tx.transmitting());
}

void test_receives_after_30_s_without_confirmation() {
    TxTracker tx;
    tx.on_tx(Keying::Normal, 1000);
    TEST_ASSERT_FALSE(tx.tick(1000 + kLimit));
    TEST_ASSERT_TRUE(tx.transmitting());
    TEST_ASSERT_TRUE(tx.tick(1000 + kLimit + 1));
    TEST_ASSERT_FALSE(tx.transmitting());
    TEST_ASSERT_FALSE(tx.tick(1000 + 2 * kLimit));
}

void test_tx_and_if_confirm_a_long_transmission() {
    TxTracker tx;
    tx.on_tx(Keying::Normal, 0);
    tx.on_if(true, 20000);
    TEST_ASSERT_FALSE(tx.tick(45000));
    tx.on_tx(Keying::Normal, 45000);
    TEST_ASSERT_FALSE(tx.tick(70000));
    TEST_ASSERT_TRUE(tx.transmitting());
}

// Fault: after the time limit the screen and the parser had different states, and the next TX changed nothing
void test_transmits_again_after_the_time_limit() {
    TxTracker tx;
    tx.on_tx(Keying::Normal, 0);
    tx.tick(kLimit + 1);
    TEST_ASSERT_TRUE(tx.on_tx(Keying::Normal, 40000));
    TEST_ASSERT_TRUE(tx.transmitting());
    TEST_ASSERT_FALSE(tx.tick(40000 + kLimit));
}

void test_time_limit_works_when_the_clock_wraps() {
    TxTracker tx;
    const uint32_t start = UINT32_MAX - 1000;
    tx.on_tx(Keying::Normal, start);
    TEST_ASSERT_FALSE(tx.tick(start + 500));
    TEST_ASSERT_FALSE(tx.tick(start + 5000));
    TEST_ASSERT_TRUE(tx.tick(start + kLimit + 1));
}

// Fault: a transmission that was confirmed at clock 0 had no time limit
void test_time_limit_works_from_clock_zero() {
    TxTracker tx;
    tx.on_tx(Keying::Normal, 0);
    TEST_ASSERT_TRUE(tx.tick(kLimit + 1));
}

void test_keeps_the_tune_carrier_until_receive() {
    TxTracker tx;
    TEST_ASSERT_TRUE(tx.on_tx(Keying::TuneCarrier, 0));
    TEST_ASSERT_TRUE(tx.transmitting());
    TEST_ASSERT_TRUE(tx.tune_carrier());
    TEST_ASSERT_FALSE(tx.on_if(true, 100));  // IF does not know what kind of transmission it is
    TEST_ASSERT_TRUE(tx.tune_carrier());
    TEST_ASSERT_TRUE(tx.on_rx());
    TEST_ASSERT_FALSE(tx.tune_carrier());
    tx.on_if(true, 200);
    TEST_ASSERT_FALSE(tx.tune_carrier());
}

void test_change_between_carrier_and_normal_is_a_change() {
    TxTracker tx;
    tx.on_tx(Keying::TuneCarrier, 0);
    TEST_ASSERT_TRUE(tx.on_tx(Keying::Normal, 100));
    TEST_ASSERT_TRUE(tx.transmitting());
    TEST_ASSERT_FALSE(tx.tune_carrier());
}

void test_tuner_active_from_start_to_stop() {
    TxTracker tx;
    TEST_ASSERT_TRUE(tx.on_tuner(true, 0));
    TEST_ASSERT_TRUE(tx.tuner_active());
    TEST_ASSERT_FALSE(tx.transmitting());  // The radio tells that itself
    TEST_ASSERT_FALSE(tx.on_tuner(true, 100));
    tx.on_if(true, 200);
    TEST_ASSERT_TRUE(tx.on_tuner(false, 3000));
    TEST_ASSERT_FALSE(tx.tuner_active());
    TEST_ASSERT_TRUE(tx.transmitting());
}

void test_if_frame_from_before_the_tuning_does_not_end_it() {
    TxTracker tx;
    tx.on_tuner(true, 0);
    TEST_ASSERT_FALSE(tx.on_if(false, 50));
    TEST_ASSERT_TRUE(tx.tuner_active());
}

void test_tuning_ends_with_the_transmission_when_its_end_was_lost() {
    TxTracker tx;
    tx.on_tuner(true, 0);
    tx.on_if(true, 100);
    TEST_ASSERT_TRUE(tx.on_rx());
    TEST_ASSERT_FALSE(tx.tuner_active());
}

void test_tuning_without_an_end_stops_after_the_time_limit() {
    TxTracker tx;
    tx.on_tuner(true, 100000);
    tx.on_if(false, 120000);
    TEST_ASSERT_FALSE(tx.tick(100000 + kLimit));
    TEST_ASSERT_TRUE(tx.tick(100000 + kLimit + 1));
    TEST_ASSERT_FALSE(tx.tuner_active());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_receives_at_start);
    RUN_TEST(test_follows_tx_and_rx_and_tells_changes_once);
    RUN_TEST(test_follows_the_if_frame_when_tx_or_rx_was_lost);
    RUN_TEST(test_receives_after_30_s_without_confirmation);
    RUN_TEST(test_tx_and_if_confirm_a_long_transmission);
    RUN_TEST(test_transmits_again_after_the_time_limit);
    RUN_TEST(test_time_limit_works_when_the_clock_wraps);
    RUN_TEST(test_time_limit_works_from_clock_zero);
    RUN_TEST(test_keeps_the_tune_carrier_until_receive);
    RUN_TEST(test_change_between_carrier_and_normal_is_a_change);
    RUN_TEST(test_tuner_active_from_start_to_stop);
    RUN_TEST(test_if_frame_from_before_the_tuning_does_not_end_it);
    RUN_TEST(test_tuning_ends_with_the_transmission_when_its_end_was_lost);
    RUN_TEST(test_tuning_without_an_end_stops_after_the_time_limit);
    return UNITY_END();
}
