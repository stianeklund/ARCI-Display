#include "filter_picture.h"

#include <initializer_list>

#include "unity.h"

using radio::filter_picture;
using radio::FilterPicture;

namespace {

void test_full_scale_follows_the_mode() {
    for (const int mode : {1, 2}) TEST_ASSERT_TRUE((FilterPicture{200, 2800, 3600}) == filter_picture(mode, 200, 2800));
    for (const int mode : {4, 5}) TEST_ASSERT_TRUE((FilterPicture{100, 5000, 5000}) == filter_picture(mode, 100, 5000));
    for (const int mode : {3, 7}) TEST_ASSERT_TRUE((FilterPicture{-550, 1950, 1800}) == filter_picture(mode, -550, 1950));
}

void test_fsk_is_drawn_at_its_own_tones() {
    for (const int mode : {6, 9}) {
        TEST_ASSERT_TRUE((FilterPicture{1950, 2450, 3600}) == filter_picture(mode, 450, 950));
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_full_scale_follows_the_mode);
    RUN_TEST(test_fsk_is_drawn_at_its_own_tones);
    return UNITY_END();
}
