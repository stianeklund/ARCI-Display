#include "setting_sender.h"

#include <string>
#include <utility>
#include <vector>

#include "unity.h"

using namespace radio;
using Setting = RadioSetting;

namespace {

constexpr RadioAvailability kReceiving = {.link = true, .power = true};
constexpr RadioAvailability kOnAir = {.link = true, .power = true, .transmitting = true};
constexpr RadioAvailability kLocked = {.link = true, .power = true, .locked = true};
constexpr RadioAvailability kNoArci = {};
constexpr RadioAvailability kRemoteLost = {.link = true, .power = true, .remote_lost = true};
constexpr RadioAvailability kRadioOff = {.link = true};
constexpr RadioAvailability kNoUpdates = {.link = true, .power = true, .updates = false};

std::vector<std::string> s_sent;
bool s_queue_full = false;
uint32_t s_now = 0;

bool send(const char *message) {
    if (s_queue_full) return false;
    s_sent.push_back(message);
    return true;
}

// Returns whether a wanted value ended
bool run(SettingSender &sender, uint32_t ms, const RadioAvailability &now = kReceiving) {
    bool ended = false;
    for (const uint32_t end = s_now + ms; s_now != end; s_now += 10) ended |= sender.tick(s_now, now, send);
    return ended;
}

void expect_sent(const std::vector<std::string> &expected) {
    const auto sent = std::exchange(s_sent, {});
    TEST_ASSERT_EQUAL_UINT32(expected.size(), sent.size());
    for (size_t i = 0; i < sent.size(); ++i) TEST_ASSERT_EQUAL_STRING(expected[i].c_str(), sent[i].c_str());
}

void test_each_setting_is_sent_as_the_radio_or_arci_expects_and_asked_back() {
    struct Case {
        Setting setting;
        int value;
        const char *command;
        const char *question;
    };
    for (const Case &c : {Case{Setting::Sidetone, 0, "EX006000000;", "EX0060000;"},
                          Case{Setting::Sidetone, 20, "EX006000020;", "EX0060000;"},
                          Case{Setting::CwPitch, 300, "EX040000000;", "EX0400000;"},
                          Case{Setting::CwPitch, 700, "EX040000008;", "EX0400000;"},
                          Case{Setting::CwPitch, 1000, "EX040000014;", "EX0400000;"},
                          Case{Setting::FmMicGain, 1, "EX05300000;", "EX0530000;"},
                          Case{Setting::FmMicGain, 3, "EX05300002;", "EX0530000;"},
                          Case{Setting::UsbInput, 9, "EX07100009;", "EX0710000;"},
                          Case{Setting::UsbOutput, 0, "EX07200000;", "EX0720000;"},
                          Case{Setting::Acc2Input, 4, "EX07300004;", "EX0730000;"},
                          Case{Setting::Acc2Output, 5, "EX07400005;", "EX0740000;"},
                          Case{Setting::FilterFollowsVfo, 1, "UIFF1;", "UIFF;"},
                          Case{Setting::TransverterByArci, 0, "UIXD0;", "UIXD;"},
                          Case{Setting::UpdatesFromArci, 1, "UIDE1;", "UIDE;"},
                          Case{Setting::AntennaConnector, 0, "AN199;", "AN;"},
                          Case{Setting::AntennaConnector, 1, "AN299;", "AN;"},
                          // KS counts the speed itself, not a position in its range
                          Case{Setting::KeyingSpeed, 4, "KS004;", "KS;"},
                          Case{Setting::KeyingSpeed, 20, "KS020;", "KS;"},
                          Case{Setting::KeyingSpeed, 60, "KS060;", "KS;"}}) {
        SettingSender sender;
        TEST_ASSERT_TRUE(sender.idle());
        TEST_ASSERT_TRUE(sender.change(c.setting, c.value, kReceiving) == Refusal::None);
        TEST_ASSERT_FALSE(sender.idle());
        run(sender, 5000);
        expect_sent({c.command, c.question});
        TEST_ASSERT_TRUE(sender.idle());
    }
}

void test_values_outside_the_range_are_never_sent() {
    SettingSender sender;
    sender.change(Setting::Sidetone, 99, kReceiving);
    TEST_ASSERT_EQUAL_INT(20, sender.wanted(Setting::Sidetone).value_or(-1));
    sender.change(Setting::CwPitch, 0, kReceiving);
    sender.change(Setting::UsbInput, -3, kReceiving);
    sender.change(Setting::FilterFollowsVfo, 7, kReceiving);
    sender.change(Setting::KeyingSpeed, 99, kReceiving);
    TEST_ASSERT_EQUAL_INT(60, sender.wanted(Setting::KeyingSpeed).value_or(-1));
    run(sender, 500);
    expect_sent({"EX006000020;", "EX040000000;", "EX07100000;", "UIFF1;", "KS060;"});
    SettingSender slow;
    slow.change(Setting::KeyingSpeed, 0, kReceiving);
    run(slow, 100);
    expect_sent({"KS004;"});
}

// A slider gives a new value each 10 ms
void test_a_held_slider_sends_ten_a_second_and_ends_with_the_last_value() {
    SettingSender sender;
    for (int i = 0; i <= 100; ++i) {
        sender.change(Setting::CwPitch, 300 + i % 14 * 50, kReceiving);
        run(sender, 10);
    }
    sender.change(Setting::CwPitch, 850, kReceiving);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(11, s_sent.size());
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(10, s_sent.size());
    s_sent.clear();
    run(sender, 2000);
    expect_sent({"EX040000011;", "EX0400000;"});
}

void test_the_first_value_goes_out_at_once() {
    SettingSender sender;
    s_now = 5;
    sender.change(Setting::UsbInput, 3, kReceiving);
    sender.tick(s_now, kReceiving, send);
    expect_sent({"EX07100003;"});
}

// The next value while a key is held comes after 90 ms
void test_no_question_while_a_key_is_held() {
    SettingSender sender;
    for (int value = 0; value < 9; ++value) {
        sender.change(Setting::UsbInput, value, kReceiving);
        run(sender, 90);
    }
    for (const std::string &message : s_sent) TEST_ASSERT_NOT_EQUAL(0, message.compare("EX0710000;"));
}

void test_an_equal_value_is_not_sent_again() {
    SettingSender sender;
    sender.change(Setting::UsbInput, 3, kReceiving);
    run(sender, 100);
    sender.change(Setting::UsbInput, 3, kReceiving);
    run(sender, 2000);
    expect_sent({"EX07100003;", "EX0710000;"});
    // There and back before the next message: the radio already has it
    sender.change(Setting::UsbInput, 4, kReceiving);
    run(sender, 50);
    sender.change(Setting::UsbInput, 5, kReceiving);
    sender.change(Setting::UsbInput, 4, kReceiving);
    run(sender, 2000);
    expect_sent({"EX07100004;", "EX0710000;"});
}

void test_a_full_queue_loses_nothing() {
    SettingSender sender;
    s_queue_full = true;
    sender.change(Setting::UsbInput, 3, kReceiving);
    run(sender, 500);
    sender.change(Setting::UsbInput, 4, kReceiving);
    sender.change(Setting::FmMicGain, 2, kReceiving);
    run(sender, 500);
    s_queue_full = false;
    run(sender, 200);
    expect_sent({"EX05300001;", "EX07100004;"});
    s_queue_full = true;
    run(sender, 3000);
    TEST_ASSERT_FALSE(sender.idle());
    s_queue_full = false;
    run(sender, 2000);
    expect_sent({"EX0530000;", "EX0710000;"});
    TEST_ASSERT_TRUE(sender.idle());
}

void test_a_held_setting_does_not_keep_others_waiting() {
    SettingSender sender;
    sender.change(Setting::Sidetone, 0, kReceiving);
    sender.change(Setting::Acc2Output, 7, kReceiving);
    for (int i = 0; i < 5; ++i) {
        sender.change(Setting::Sidetone, i, kReceiving);
        run(sender, 100);
    }
    bool found = false;
    for (const std::string &message : s_sent) found |= message == "EX07400007;";
    TEST_ASSERT_TRUE(found);
}

void test_the_wanted_value_ends_after_the_time_for_the_answer() {
    SettingSender sender;
    TEST_ASSERT_FALSE(sender.wanted(Setting::CwPitch).has_value());
    sender.change(Setting::CwPitch, 800, kReceiving);
    TEST_ASSERT_EQUAL_INT(800, sender.wanted(Setting::CwPitch).value_or(-1));
    TEST_ASSERT_FALSE(run(sender, SettingSender::kAskAfterMs + 100));
    expect_sent({"EX040000010;", "EX0400000;"});
    TEST_ASSERT_EQUAL_INT(800, sender.wanted(Setting::CwPitch).value_or(-1));
    TEST_ASSERT_TRUE(run(sender, SettingSender::kAnswerMs + 100));
    TEST_ASSERT_FALSE(sender.wanted(Setting::CwPitch).has_value());
}

void test_a_change_after_the_question_starts_again() {
    SettingSender sender;
    sender.change(Setting::CwPitch, 800, kReceiving);
    run(sender, 500);
    sender.change(Setting::CwPitch, 750, kReceiving);
    run(sender, 5000);
    expect_sent({"EX040000010;", "EX0400000;", "EX040000009;", "EX0400000;"});
}

void expect_refusal(Setting setting, Refusal locked, Refusal on_air, Refusal radio_off, Refusal remote_lost) {
    TEST_ASSERT_TRUE(refusal(setting, kReceiving) == Refusal::None);
    TEST_ASSERT_TRUE(refusal(setting, kLocked) == locked);
    TEST_ASSERT_TRUE(refusal(setting, kOnAir) == on_air);
    const Refusal unknown = on_air == Refusal::OnAir ? Refusal::TransmitUnknown : Refusal::None;
    TEST_ASSERT_TRUE(refusal(setting, {.link = true, .power = true, .transmit_known = false}) == unknown);
    TEST_ASSERT_TRUE(refusal(setting, kRadioOff) == radio_off);
    TEST_ASSERT_TRUE(refusal(setting, kNoArci) == Refusal::NoArci);
    TEST_ASSERT_TRUE(refusal(setting, kRemoteLost) == remote_lost);
    // Both at once: what is for the radio says that the call is down
    const Refusal both = remote_lost == Refusal::None ? Refusal::NoArci : remote_lost;
    TEST_ASSERT_TRUE(refusal(setting, {.remote_lost = true}) == both);
}

// As in the mockup: menu levels can be set on transmit. So can the keying speed
void test_refusals() {
    for (const Setting menu : {Setting::Sidetone, Setting::CwPitch, Setting::FmMicGain, Setting::UsbInput,
                               Setting::UsbOutput, Setting::Acc2Input, Setting::Acc2Output, Setting::KeyingSpeed}) {
        expect_refusal(menu, Refusal::Locked, Refusal::None, Refusal::RadioOff, Refusal::RemoteLost);
    }
    // These three are ARCI's own
    expect_refusal(Setting::FilterFollowsVfo, Refusal::Locked, Refusal::None, Refusal::None, Refusal::None);
    expect_refusal(Setting::TransverterByArci, Refusal::Locked, Refusal::OnAir, Refusal::None, Refusal::None);
    expect_refusal(Setting::UpdatesFromArci, Refusal::None, Refusal::None, Refusal::None, Refusal::None);
    expect_refusal(Setting::AntennaConnector, Refusal::Locked, Refusal::OnAir, Refusal::RadioOff, Refusal::RemoteLost);
    TEST_ASSERT_TRUE(refusal(Setting::UsbInput, {.locked = true}) == Refusal::Locked);
}

void test_a_refused_change_is_not_kept() {
    SettingSender sender;
    TEST_ASSERT_TRUE(sender.change(Setting::AntennaConnector, 1, kOnAir) == Refusal::OnAir);
    TEST_ASSERT_TRUE(sender.idle());
    TEST_ASSERT_FALSE(sender.wanted(Setting::AntennaConnector).has_value());
    run(sender, 1000);
    expect_sent({});
}

// The transmission starts before the message left
void test_a_waiting_change_ends_when_it_becomes_refused() {
    SettingSender sender;
    s_queue_full = true;
    sender.change(Setting::AntennaConnector, 1, kReceiving);
    run(sender, 50);
    s_queue_full = false;
    TEST_ASSERT_TRUE(run(sender, 1000, kOnAir));
    TEST_ASSERT_TRUE(sender.idle());
    run(sender, 1000);
    expect_sent({});
}

// The radio has the value before the last one, so that one is shown and asked
void test_a_refusal_in_the_middle_asks_what_the_radio_has() {
    SettingSender sender;
    sender.change(Setting::UsbInput, 3, kReceiving);
    run(sender, 20);
    sender.change(Setting::UsbInput, 4, kReceiving);
    TEST_ASSERT_TRUE(run(sender, 10, kLocked));
    TEST_ASSERT_EQUAL_INT(3, sender.wanted(Setting::UsbInput).value_or(-1));
    run(sender, 2000, kLocked);
    expect_sent({"EX07100003;", "EX0710000;"});
    TEST_ASSERT_TRUE(sender.idle());
}

void test_nothing_is_sent_without_arci_and_the_question_follows_later() {
    SettingSender sender;
    sender.change(Setting::UsbInput, 3, kReceiving);
    run(sender, 400);
    sender.change(Setting::Sidetone, 9, kReceiving);
    s_sent.clear();
    run(sender, 30'000, kNoArci);
    expect_sent({});
    TEST_ASSERT_FALSE(sender.wanted(Setting::Sidetone).has_value());
    run(sender, 3000);
    expect_sent({"EX0710000;"});
    TEST_ASSERT_TRUE(sender.idle());
}

void test_nothing_for_the_radio_is_sent_while_remote_is_lost() {
    SettingSender sender;
    sender.change(Setting::UsbInput, 3, kReceiving);
    run(sender, 400);
    expect_sent({"EX07100003;", "EX0710000;"});
    s_queue_full = true;
    sender.change(Setting::FmMicGain, 2, kReceiving);
    run(sender, 50);
    s_queue_full = false;
    TEST_ASSERT_TRUE(sender.change(Setting::UsbInput, 5, kRemoteLost) == Refusal::RemoteLost);
    TEST_ASSERT_TRUE(run(sender, 30'000, kRemoteLost));  // What did not leave never does
    expect_sent({});
    TEST_ASSERT_FALSE(sender.wanted(Setting::FmMicGain).has_value());
    // ARCI is still told what is its own
    TEST_ASSERT_TRUE(sender.change(Setting::UpdatesFromArci, 0, kRemoteLost) == Refusal::None);
    run(sender, 2000, kRemoteLost);
    expect_sent({"UIDE0;", "UIDE;"});
    run(sender, 3000);
    expect_sent({"EX0710000;"});
    TEST_ASSERT_TRUE(sender.idle());
}

// ARCI takes values with its updates off, but does not answer
void test_questions_wait_for_the_updates() {
    SettingSender sender;
    sender.change(Setting::UsbInput, 3, kNoUpdates);
    run(sender, 3000, kNoUpdates);
    expect_sent({"EX07100003;"});
    TEST_ASSERT_EQUAL_INT(3, sender.wanted(Setting::UsbInput).value_or(-1));
    sender.change(Setting::UpdatesFromArci, 1, kNoUpdates);
    run(sender, 1000, kNoUpdates);
    expect_sent({"UIDE1;", "UIDE;"});
    run(sender, 1000);
    expect_sent({"EX0710000;"});
}

void test_the_clock_can_start_again() {
    SettingSender sender;
    s_now = UINT32_MAX - 200 - (UINT32_MAX - 200) % 10;
    sender.change(Setting::UsbInput, 3, kReceiving);
    run(sender, 3000);
    expect_sent({"EX07100003;", "EX0710000;"});
    TEST_ASSERT_TRUE(sender.idle());
}

}  // namespace

void setUp() {
    s_sent.clear();
    s_queue_full = false;
    s_now = 0;
}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_each_setting_is_sent_as_the_radio_or_arci_expects_and_asked_back);
    RUN_TEST(test_values_outside_the_range_are_never_sent);
    RUN_TEST(test_a_held_slider_sends_ten_a_second_and_ends_with_the_last_value);
    RUN_TEST(test_the_first_value_goes_out_at_once);
    RUN_TEST(test_no_question_while_a_key_is_held);
    RUN_TEST(test_an_equal_value_is_not_sent_again);
    RUN_TEST(test_a_full_queue_loses_nothing);
    RUN_TEST(test_a_held_setting_does_not_keep_others_waiting);
    RUN_TEST(test_the_wanted_value_ends_after_the_time_for_the_answer);
    RUN_TEST(test_a_change_after_the_question_starts_again);
    RUN_TEST(test_refusals);
    RUN_TEST(test_a_refused_change_is_not_kept);
    RUN_TEST(test_a_waiting_change_ends_when_it_becomes_refused);
    RUN_TEST(test_a_refusal_in_the_middle_asks_what_the_radio_has);
    RUN_TEST(test_nothing_is_sent_without_arci_and_the_question_follows_later);
    RUN_TEST(test_nothing_for_the_radio_is_sent_while_remote_is_lost);
    RUN_TEST(test_questions_wait_for_the_updates);
    RUN_TEST(test_the_clock_can_start_again);
    return UNITY_END();
}
