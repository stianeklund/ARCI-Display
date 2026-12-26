#include "antenna_request.h"

#include "unity.h"

using radio::AntennaRequest;

namespace {

constexpr uint32_t kStart = UINT32_MAX - 300;  // The clock goes round

void expect(int antenna, uint32_t time_left_ms, AntennaRequest::Taken taken) {
    TEST_ASSERT_EQUAL(antenna, taken.antenna);
    TEST_ASSERT_EQUAL_UINT32(time_left_ms, taken.time_left_ms);
}

void test_is_taken_once() {
    AntennaRequest request;
    request.allow(true);
    expect(0, 0, request.take(kStart));
    request.ask(8, kStart);
    expect(8, 1000, request.take(kStart));
    expect(0, 0, request.take(kStart));
}

void test_the_last_one_counts() {
    AntennaRequest request;
    request.allow(true);
    request.ask(2, kStart);
    request.ask(5, kStart + 100);
    expect(5, 990, request.take(kStart + 110));
}

void test_grows_too_old() {
    AntennaRequest request;
    request.allow(true);
    request.ask(1, kStart);
    expect(1, 1, request.take(kStart + 999));
    constexpr uint32_t kAges[] = {1000, 5000, 3'600'000};
    for (const uint32_t age : kAges) {
        request.ask(1, kStart);
        expect(1, 0, request.take(kStart + age));
    }
}

void test_only_what_is_allowed_when_it_is_taken() {
    AntennaRequest request;
    request.ask(3, kStart);
    expect(3, 0, request.take(kStart));  // Nobody has allowed it yet
    request.allow(true);
    request.ask(3, kStart);
    request.allow(false);
    expect(3, 0, request.take(kStart + 1));
    request.ask(3, kStart);
    request.allow(true);
    expect(3, 999, request.take(kStart + 1));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_is_taken_once);
    RUN_TEST(test_the_last_one_counts);
    RUN_TEST(test_grows_too_old);
    RUN_TEST(test_only_what_is_allowed_when_it_is_taken);
    return UNITY_END();
}
