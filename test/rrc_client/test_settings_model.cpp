// Ranges, defaults and what a profile may hold
#include <cstring>
#include <string>

#include "settings_model.h"
#include "unity.h"

using rrc::Setting;

namespace {

rrc::Profile profile_with(const char *host) {
    rrc::Profile profile;
    std::strncpy(profile.host.data(), host, profile.host.size() - 1);
    return profile;
}

}  // namespace

void setUp() {}
void tearDown() {}

static void every_default_is_a_value_of_its_range() {
    const rrc::CommonSettings settings = rrc::default_settings({}).common;
    for (size_t i = 0; i < rrc::kSettings; ++i) {
        const auto setting = static_cast<Setting>(i);
        TEST_ASSERT_TRUE(rrc::setting_range(setting).holds(rrc::setting_value(settings, setting)));
        TEST_ASSERT_TRUE(rrc::setting_range(setting).holds(rrc::setting_range(setting).max));
    }
    TEST_ASSERT_EQUAL_UINT8(50, settings.key_delay_ms);
    TEST_ASSERT_EQUAL_UINT8(60, settings.jitter_ms);
    TEST_ASSERT_EQUAL_UINT16(rrc::kSidetonePitchOfRadio, settings.sidetone_pitch_hz);
    TEST_ASSERT_EQUAL_UINT8(0, settings.selected_profile);
    TEST_ASSERT_EQUAL_UINT8(0, settings.sidetone_to_pc);
    TEST_ASSERT_FALSE(settings.full_duplex);
    TEST_ASSERT_EQUAL_UINT16(0, settings.ptt_off_mute_ms);
    TEST_ASSERT_EQUAL_UINT8(20, settings.pc_volume);
}

static void the_options_are_the_defaults_and_profile_1() {
    const rrc::SettingsData data = rrc::default_settings({.host = "radio.example",
                                                          .user = "someone",
                                                          .password = "made-up",
                                                          .connect_at_start = true,
                                                          .speaker_percent = 30,
                                                          .paddle_reverse = true,
                                                          .mic_gain_db = 36,
                                                          .tx_limit_s = 30});
    TEST_ASSERT_EQUAL_STRING("radio.example", data.profiles[0].profile.host.data());
    TEST_ASSERT_EQUAL_STRING("someone", data.profiles[0].profile.user.data());
    TEST_ASSERT_EQUAL_STRING("made-up", data.profiles[0].password.data());
    TEST_ASSERT_TRUE(data.profiles[1].profile.empty());
    TEST_ASSERT_EQUAL_STRING("1258", data.profiles[1].profile.user.data());
    TEST_ASSERT_TRUE(data.common.connect_at_start);
    TEST_ASSERT_EQUAL_UINT8(6, data.common.speaker_volume);  // As loud as 30 % of the codec
    TEST_ASSERT_EQUAL_UINT8(6, data.common.sidetone_volume);
    TEST_ASSERT_TRUE(data.common.paddle_reverse);
    TEST_ASSERT_EQUAL_UINT8(36, data.common.mic_gain_db);
    TEST_ASSERT_EQUAL_UINT16(30, data.common.tx_limit_s);
}

static void options_between_the_steps_or_out_of_range_are_brought_in() {
    const rrc::CommonSettings low =
        rrc::default_settings({.speaker_percent = 58, .mic_gain_db = 20, .tx_limit_s = 5}).common;
    TEST_ASSERT_EQUAL_UINT8(12, low.speaker_volume);
    TEST_ASSERT_EQUAL_UINT8(18, low.mic_gain_db);
    TEST_ASSERT_EQUAL_UINT16(30, low.tx_limit_s);
    const rrc::CommonSettings high =
        rrc::default_settings({.speaker_percent = 400, .mic_gain_db = 99, .tx_limit_s = 100000}).common;
    TEST_ASSERT_EQUAL_UINT8(20, high.speaker_volume);
    TEST_ASSERT_EQUAL_UINT8(42, high.mic_gain_db);
    TEST_ASSERT_EQUAL_UINT16(600, high.tx_limit_s);
}

static void texts_of_the_options_that_do_not_fit_are_left_out() {
    const std::string too_long(40, 'a');
    const rrc::SettingsData data = rrc::default_settings({.host = too_long, .user = "u", .password = "01234567890"});
    TEST_ASSERT_TRUE(data.profiles[0].profile.empty());
    TEST_ASSERT_EQUAL_STRING("", data.profiles[0].password.data());
}

static void a_value_that_is_not_taken_changes_nothing() {
    rrc::CommonSettings settings;
    TEST_ASSERT_TRUE(rrc::set_value(settings, Setting::kKeyDelayMs, 250));
    TEST_ASSERT_FALSE(rrc::set_value(settings, Setting::kKeyDelayMs, 260));
    TEST_ASSERT_FALSE(rrc::set_value(settings, Setting::kKeyDelayMs, 55));
    TEST_ASSERT_FALSE(rrc::set_value(settings, Setting::kKeyDelayMs, -10));
    TEST_ASSERT_EQUAL_UINT8(250, settings.key_delay_ms);
    TEST_ASSERT_FALSE(rrc::set_value(settings, Setting::kConnectAtStart, 2));
    TEST_ASSERT_FALSE(rrc::set_value(settings, static_cast<Setting>(200), 0));
}

static void every_setting_takes_every_value_of_its_range_and_gives_it_back() {
    for (size_t i = 0; i < rrc::kSettings; ++i) {
        const auto setting = static_cast<Setting>(i);
        const rrc::SettingRange range = rrc::setting_range(setting);
        rrc::CommonSettings settings;
        for (int value = range.min; value <= range.max; value += range.step) {
            TEST_ASSERT_TRUE(rrc::set_value(settings, setting, value));
            TEST_ASSERT_EQUAL_INT(value, rrc::setting_value(settings, setting));
        }
    }
}

static void the_sidetone_pitch_is_the_radios_or_a_fixed_one_from_300_to_1000() {
    rrc::CommonSettings settings;
    TEST_ASSERT_EQUAL_UINT16(250, rrc::kSidetonePitchOfRadio);  // Stored like this: must not change
    for (const int taken : {250, 300, 600, 1000}) {
        TEST_ASSERT_TRUE(rrc::set_value(settings, Setting::kSidetonePitchHz, taken));
    }
    for (const int refused : {0, 200, 325, 1050, 1200}) {
        TEST_ASSERT_FALSE(rrc::set_value(settings, Setting::kSidetonePitchHz, refused));
    }
    TEST_ASSERT_EQUAL_UINT16(1000, settings.sidetone_pitch_hz);
}

static void the_sidetone_to_the_pc_has_the_steps_of_the_displays() {
    rrc::CommonSettings settings;
    TEST_ASSERT_TRUE(rrc::set_value(settings, Setting::kSidetoneToPc, 20));
    TEST_ASSERT_EQUAL_UINT8(20, settings.sidetone_to_pc);
    TEST_ASSERT_EQUAL_UINT8(12, settings.sidetone_volume);
    TEST_ASSERT_EQUAL_INT(20, rrc::setting_value(settings, Setting::kSidetoneToPc));
    TEST_ASSERT_FALSE(rrc::set_value(settings, Setting::kSidetoneToPc, 21));
    TEST_ASSERT_TRUE(rrc::set_value(settings, Setting::kSidetoneToPc, 0));
    TEST_ASSERT_EQUAL_UINT8(0, settings.sidetone_to_pc);
}

static void the_volume_to_the_pc_has_the_steps_of_the_speakers() {
    rrc::CommonSettings settings;
    TEST_ASSERT_TRUE(rrc::set_value(settings, Setting::kPcVolume, 0));
    TEST_ASSERT_EQUAL_INT(0, rrc::setting_value(settings, Setting::kPcVolume));
    TEST_ASSERT_TRUE(rrc::set_value(settings, Setting::kPcVolume, 13));
    TEST_ASSERT_FALSE(rrc::set_value(settings, Setting::kPcVolume, 21));
    TEST_ASSERT_EQUAL_UINT8(13, settings.pc_volume);
    TEST_ASSERT_EQUAL_UINT8(12, settings.speaker_volume);
}

static void the_radio_tells_speed_and_pitch_each_by_itself() {
    rrc::Cw cw = {.speed_wpm = 20, .pitch_hz = 600};
    TEST_ASSERT_TRUE(rrc::take_radio_cw(cw, 25, 0));  // No pitch told
    TEST_ASSERT_EQUAL_UINT8(25, cw.speed_wpm);
    TEST_ASSERT_EQUAL_UINT16(600, cw.pitch_hz);
    TEST_ASSERT_TRUE(rrc::take_radio_cw(cw, 0, 700));  // No speed told
    TEST_ASSERT_EQUAL_UINT8(25, cw.speed_wpm);
    TEST_ASSERT_EQUAL_UINT16(700, cw.pitch_hz);
    TEST_ASSERT_TRUE(rrc::take_radio_cw(cw, 4, 300));  // Below the keyer's speed
    TEST_ASSERT_EQUAL_UINT8(10, cw.speed_wpm);
    TEST_ASSERT_TRUE(rrc::take_radio_cw(cw, 60, 1200));
    TEST_ASSERT_EQUAL_UINT8(40, cw.speed_wpm);
    TEST_ASSERT_EQUAL_UINT16(1200, cw.pitch_hz);
    TEST_ASSERT_FALSE(rrc::take_radio_cw(cw, 3, 700));
    TEST_ASSERT_FALSE(rrc::take_radio_cw(cw, 61, 0));
    TEST_ASSERT_FALSE(rrc::take_radio_cw(cw, 25, 299));
    TEST_ASSERT_FALSE(rrc::take_radio_cw(cw, 25, 1201));
    TEST_ASSERT_EQUAL_UINT8(40, cw.speed_wpm);
    TEST_ASSERT_EQUAL_UINT16(1200, cw.pitch_hz);
}

static void the_keyer_takes_the_radios_pitch_or_the_set_one() {
    rrc::CommonSettings settings;
    settings.paddle_reverse = true;
    settings.key_delay_ms = 80;
    rrc::KeyerSettings keyer = rrc::keyer_settings(settings, {.speed_wpm = 28, .pitch_hz = 700});
    TEST_ASSERT_EQUAL_UINT8(28, keyer.speed_wpm);
    TEST_ASSERT_EQUAL_UINT16(700, keyer.sidetone_hz);
    TEST_ASSERT_TRUE(keyer.paddle_reverse);
    TEST_ASSERT_EQUAL_UINT8(80, keyer.key_delay_ms);
    TEST_ASSERT_TRUE(rrc::set_value(settings, Setting::kSidetonePitchHz, 600));
    keyer = rrc::keyer_settings(settings, {.speed_wpm = 28, .pitch_hz = 300});
    TEST_ASSERT_EQUAL_UINT8(28, keyer.speed_wpm);  // The speed is still the radio's
    TEST_ASSERT_EQUAL_UINT16(600, keyer.sidetone_hz);
    TEST_ASSERT_FALSE(keyer.straight_key);  // A paddle at first
    TEST_ASSERT_TRUE(rrc::set_value(settings, Setting::kStraightKey, 1));
    TEST_ASSERT_TRUE(rrc::keyer_settings(settings, {.speed_wpm = 28, .pitch_hz = 300}).straight_key);
}

static void profile_texts() {
    TEST_ASSERT_TRUE(rrc::valid_profile(profile_with("10.0.0.2")));
    TEST_ASSERT_TRUE(rrc::valid_profile({}));
    TEST_ASSERT_FALSE(rrc::valid_profile(profile_with("two words")));
    TEST_ASSERT_FALSE(rrc::valid_profile(profile_with("line\nbreak")));
    rrc::Profile profile = profile_with("host");
    std::strcpy(profile.name.data(), "At home \xc3\xb8");  // UTF-8 and spaces are fine in a name
    TEST_ASSERT_TRUE(rrc::valid_profile(profile));
    std::strcpy(profile.user.data(), "a\"b");
    TEST_ASSERT_FALSE(rrc::valid_profile(profile));
    profile = profile_with("host");
    profile.name.fill('x');  // Not terminated
    TEST_ASSERT_FALSE(rrc::valid_profile(profile));
    profile = profile_with("host");
    profile.audio_port = 0;
    TEST_ASSERT_FALSE(rrc::valid_profile(profile));
    TEST_ASSERT_TRUE(rrc::valid_password(""));
    TEST_ASSERT_TRUE(rrc::valid_password("0123456789"));
    TEST_ASSERT_FALSE(rrc::valid_password("0123456789a"));
    TEST_ASSERT_FALSE(rrc::valid_password("a\tb"));
}

static void jitter_buffer_of_so_much_sound() {
    const rrc::JitterPackets usual = rrc::jitter_packets(60, 20);
    TEST_ASSERT_EQUAL_UINT8(3, usual.start);  // OpenRRC's own default: 3 of 4 packets
    TEST_ASSERT_EQUAL_UINT8(4, usual.size);
    const rrc::JitterPackets least = rrc::jitter_packets(40, 20);
    TEST_ASSERT_EQUAL_UINT8(2, least.start);
    TEST_ASSERT_EQUAL_UINT8(3, least.size);
    const rrc::JitterPackets most = rrc::jitter_packets(160, 20);
    TEST_ASSERT_EQUAL_UINT8(8, most.start);
    TEST_ASSERT_EQUAL_UINT8(11, most.size);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(every_default_is_a_value_of_its_range);
    RUN_TEST(the_options_are_the_defaults_and_profile_1);
    RUN_TEST(options_between_the_steps_or_out_of_range_are_brought_in);
    RUN_TEST(texts_of_the_options_that_do_not_fit_are_left_out);
    RUN_TEST(a_value_that_is_not_taken_changes_nothing);
    RUN_TEST(every_setting_takes_every_value_of_its_range_and_gives_it_back);
    RUN_TEST(the_sidetone_pitch_is_the_radios_or_a_fixed_one_from_300_to_1000);
    RUN_TEST(the_sidetone_to_the_pc_has_the_steps_of_the_displays);
    RUN_TEST(the_volume_to_the_pc_has_the_steps_of_the_speakers);
    RUN_TEST(the_radio_tells_speed_and_pitch_each_by_itself);
    RUN_TEST(the_keyer_takes_the_radios_pitch_or_the_set_one);
    RUN_TEST(profile_texts);
    RUN_TEST(jitter_buffer_of_so_much_sound);
    return UNITY_END();
}
