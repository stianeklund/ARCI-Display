// The stored form: it comes back as it was, and damaged data does no harm
#include <array>
#include <cstring>
#include <random>
#include <vector>

#include "settings_codec.h"
#include "unity.h"

namespace {

using Blob = std::array<uint8_t, rrc::kBlobMax>;

rrc::CommonSettings changed_common() {
    return {.selected_profile = 3,
            .connect_at_start = true,
            .speaker_volume = 17,
            .sidetone_volume = 0,
            .key_delay_ms = 120,
            .paddle_reverse = true,
            .mic_gain_db = 6,
            .tx_limit_s = 570,
            .jitter_ms = 140,
            .sidetone_pitch_hz = 650,
            .sidetone_to_pc = 14,
            .straight_key = true,
            .full_duplex = true,
            .ptt_off_mute_ms = 450,
            .pc_volume = 7};
}

rrc::StoredProfile full_profile() {
    rrc::StoredProfile stored;
    rrc::Profile &profile = stored.profile;
    std::strcpy(profile.name.data(), "sixteen bytes!!!");
    std::strcpy(profile.host.data(), "a-name-of-thirty-two-bytes.net.x");
    std::strcpy(profile.user.data(), "abcdefghijklmnopqrstuvwxyz012345");
    profile.sip_port = 5060;
    profile.audio_port = 40000;
    profile.data_port = 65535;
    std::strcpy(stored.password.data(), "0123456789");
    return stored;
}

void assert_same(const rrc::StoredProfile &a, const rrc::StoredProfile &b) {
    TEST_ASSERT_EQUAL_STRING(a.profile.name.data(), b.profile.name.data());
    TEST_ASSERT_EQUAL_STRING(a.profile.host.data(), b.profile.host.data());
    TEST_ASSERT_EQUAL_STRING(a.profile.user.data(), b.profile.user.data());
    TEST_ASSERT_EQUAL_STRING(a.password.data(), b.password.data());
    TEST_ASSERT_EQUAL_UINT16(a.profile.sip_port, b.profile.sip_port);
    TEST_ASSERT_EQUAL_UINT16(a.profile.audio_port, b.profile.audio_port);
    TEST_ASSERT_EQUAL_UINT16(a.profile.data_port, b.profile.data_port);
}

// An item of the blob: tag, length, value
void add(std::vector<uint8_t> &blob, uint8_t tag, std::initializer_list<uint8_t> value) {
    blob.push_back(tag);
    blob.push_back(static_cast<uint8_t>(value.size()));
    blob.insert(blob.end(), value);
}

}  // namespace

void setUp() {}
void tearDown() {}

static void common_settings_come_back() {
    Blob blob{};
    const size_t length = rrc::encode_common(changed_common(), blob);
    TEST_ASSERT_GREATER_THAN(1, length);
    TEST_ASSERT_EQUAL_UINT8(rrc::kSettingsVersion, blob[0]);
    rrc::CommonSettings read;
    rrc::decode_common({blob.data(), length}, read);
    TEST_ASSERT_TRUE(read == changed_common());
}

static void the_longest_profile_comes_back_and_fits() {
    Blob blob{};
    const size_t length = rrc::encode_profile(full_profile(), blob);
    TEST_ASSERT_GREATER_THAN(1, length);
    rrc::StoredProfile read;
    rrc::decode_profile({blob.data(), length}, read);
    assert_same(full_profile(), read);
    std::array<uint8_t, 20> small{};
    TEST_ASSERT_EQUAL(0, rrc::encode_profile(full_profile(), small));
}

static void nothing_stored_leaves_the_defaults() {
    rrc::CommonSettings common = changed_common();
    rrc::decode_common({}, common);
    TEST_ASSERT_TRUE(common == changed_common());
    rrc::StoredProfile profile = full_profile();
    rrc::decode_profile({}, profile);
    assert_same(full_profile(), profile);
}

static void cut_off_data_gives_the_whole_items_before_the_cut() {
    Blob blob{};
    const size_t length = rrc::encode_common(changed_common(), blob);
    for (size_t cut = 0; cut < length; ++cut) {
        rrc::CommonSettings read;
        rrc::decode_common({blob.data(), cut}, read);
        const rrc::CommonSettings defaults;
        const rrc::CommonSettings whole = changed_common();
        TEST_ASSERT_TRUE(read.jitter_ms == defaults.jitter_ms || read.jitter_ms == whole.jitter_ms);
        TEST_ASSERT_TRUE(read.tx_limit_s == defaults.tx_limit_s || read.tx_limit_s == whole.tx_limit_s);
        TEST_ASSERT_TRUE(read.sidetone_pitch_hz == defaults.sidetone_pitch_hz ||
                         read.sidetone_pitch_hz == whole.sidetone_pitch_hz);
    }
    rrc::CommonSettings read;
    rrc::decode_common({blob.data(), length - 1}, read);
    TEST_ASSERT_EQUAL_UINT8(17, read.speaker_volume);  // An early item
    TEST_ASSERT_EQUAL_UINT8(14, read.sidetone_to_pc);
    TEST_ASSERT_TRUE(read.full_duplex);
    TEST_ASSERT_EQUAL_UINT16(450, read.ptt_off_mute_ms);
    TEST_ASSERT_EQUAL_UINT8(20, read.pc_volume);  // The last one is cut
}

// As firmware before the sidetone pitch wrote it: tags 1 to 9
static void data_from_before_the_sidetone_pitch_gives_the_radios() {
    std::vector<uint8_t> blob = {rrc::kSettingsVersion};
    add(blob, 1, {3});
    add(blob, 2, {1});
    add(blob, 3, {17});
    add(blob, 4, {0});
    add(blob, 5, {120});
    add(blob, 6, {1});
    add(blob, 7, {6});
    add(blob, 8, {0x3a, 2});
    add(blob, 9, {140});
    rrc::CommonSettings read;
    rrc::decode_common(blob, read);
    TEST_ASSERT_EQUAL_UINT16(rrc::kSidetonePitchOfRadio, read.sidetone_pitch_hz);
    TEST_ASSERT_EQUAL_UINT16(570, read.tx_limit_s);
    TEST_ASSERT_EQUAL_UINT8(140, read.jitter_ms);
}

static void the_sidetone_pitch_is_two_bytes_under_its_own_tag() {
    std::vector<uint8_t> blob = {rrc::kSettingsVersion};
    add(blob, 10, {0x58, 2});  // 600
    rrc::CommonSettings read;
    rrc::decode_common(blob, read);
    TEST_ASSERT_EQUAL_UINT16(600, read.sidetone_pitch_hz);
    for (const uint16_t refused : {0, 200, 275, 1050}) {
        blob = {rrc::kSettingsVersion};
        add(blob, 10, {static_cast<uint8_t>(refused), static_cast<uint8_t>(refused >> 8)});
        rrc::decode_common(blob, read);
        TEST_ASSERT_EQUAL_UINT16(600, read.sidetone_pitch_hz);
    }
}

// As firmware before "sidetone to PC" wrote it: tags 1 to 10
static void data_from_before_the_sidetone_to_pc_has_it_off() {
    std::vector<uint8_t> blob = {rrc::kSettingsVersion};
    add(blob, 10, {0x58, 2});
    rrc::CommonSettings read;
    rrc::decode_common(blob, read);
    TEST_ASSERT_EQUAL_UINT8(0, read.sidetone_to_pc);
    add(blob, 11, {20});
    rrc::decode_common(blob, read);
    TEST_ASSERT_EQUAL_UINT8(20, read.sidetone_to_pc);
    add(blob, 11, {21});
    rrc::decode_common(blob, read);
    TEST_ASSERT_EQUAL_UINT8(20, read.sidetone_to_pc);
}

// As firmware before "KEY jack" wrote it: tags 1 to 11
static void data_from_before_the_key_jack_has_a_paddle() {
    std::vector<uint8_t> blob = {rrc::kSettingsVersion};
    add(blob, 6, {1});  // Paddle reverse
    add(blob, 11, {1});
    rrc::CommonSettings read;
    rrc::decode_common(blob, read);
    TEST_ASSERT_FALSE(read.straight_key);
    TEST_ASSERT_TRUE(read.paddle_reverse);
    add(blob, 12, {1});
    rrc::decode_common(blob, read);
    TEST_ASSERT_TRUE(read.straight_key);
}

// As firmware before full duplex wrote it: tags 1 to 12
static void data_from_before_full_duplex_mutes_with_ptt_only() {
    std::vector<uint8_t> blob = {rrc::kSettingsVersion};
    add(blob, 12, {1});
    rrc::CommonSettings read;
    rrc::decode_common(blob, read);
    TEST_ASSERT_FALSE(read.full_duplex);
    TEST_ASSERT_EQUAL_UINT16(0, read.ptt_off_mute_ms);
    add(blob, 13, {1});
    add(blob, 14, {0xf4, 1});  // 500
    rrc::decode_common(blob, read);
    TEST_ASSERT_TRUE(read.full_duplex);
    TEST_ASSERT_EQUAL_UINT16(500, read.ptt_off_mute_ms);
    add(blob, 14, {0x26, 2});  // 550
    add(blob, 14, {25, 0});
    rrc::decode_common(blob, read);
    TEST_ASSERT_EQUAL_UINT16(500, read.ptt_off_mute_ms);
}

static void a_value_out_of_range_falls_back_alone() {
    std::vector<uint8_t> blob = {rrc::kSettingsVersion};
    add(blob, 1, {9});        // Profile: there are five
    add(blob, 3, {21});       // Speaker volume
    add(blob, 4, {5});        // Sidetone volume: good
    add(blob, 5, {55});       // Key delay: between two steps
    add(blob, 7, {1, 2, 3});  // Mic gain: wrong length
    add(blob, 8, {0x58, 2});  // Transmit limit 600: good
    rrc::CommonSettings read;
    rrc::decode_common(blob, read);
    TEST_ASSERT_EQUAL_UINT8(0, read.selected_profile);
    TEST_ASSERT_EQUAL_UINT8(12, read.speaker_volume);
    TEST_ASSERT_EQUAL_UINT8(5, read.sidetone_volume);
    TEST_ASSERT_EQUAL_UINT8(50, read.key_delay_ms);
    TEST_ASSERT_EQUAL_UINT8(24, read.mic_gain_db);
    TEST_ASSERT_EQUAL_UINT16(600, read.tx_limit_s);
}

static void a_text_that_is_not_taken_falls_back_alone() {
    std::vector<uint8_t> blob = {rrc::kSettingsVersion};
    add(blob, 1, {'o', 'k'});
    add(blob, 2, {'a', ' ', 'b'});  // Host with a space
    add(blob, 3, {'a', 0, 'b'});    // A zero inside
    add(blob, 4, {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a'});  // Password too long
    add(blob, 5, {0, 0});           // Port 0
    add(blob, 6, {0x10, 0x27});     // Port 10000
    rrc::StoredProfile read;
    rrc::decode_profile(blob, read);
    TEST_ASSERT_EQUAL_STRING("ok", read.profile.name.data());
    TEST_ASSERT_TRUE(read.profile.empty());
    TEST_ASSERT_EQUAL_STRING("1258", read.profile.user.data());
    TEST_ASSERT_EQUAL_STRING("", read.password.data());
    TEST_ASSERT_EQUAL_UINT16(13000, read.profile.sip_port);
    TEST_ASSERT_EQUAL_UINT16(10000, read.profile.audio_port);
}

// As firmware before the PC's volume wrote it: no tag 15
static void data_from_before_the_pc_volume_has_it_as_it_comes() {
    std::vector<uint8_t> blob = {rrc::kSettingsVersion};
    add(blob, 3, {7});
    add(blob, 14, {0x2c, 1});
    rrc::CommonSettings read;
    rrc::decode_common(blob, read);
    TEST_ASSERT_EQUAL_UINT16(300, read.ptt_off_mute_ms);
    TEST_ASSERT_EQUAL_UINT8(20, read.pc_volume);
    add(blob, 15, {21});  // Refused
    rrc::decode_common(blob, read);
    TEST_ASSERT_EQUAL_UINT8(20, read.pc_volume);
    add(blob, 15, {0});
    rrc::decode_common(blob, read);
    TEST_ASSERT_EQUAL_UINT8(0, read.pc_volume);
}

static void a_newer_version_still_gives_what_is_known() {
    std::vector<uint8_t> blob = {rrc::kSettingsVersion + 1};
    add(blob, 200, {1, 2, 3, 4});
    add(blob, 3, {7});
    rrc::CommonSettings read;
    rrc::decode_common(blob, read);
    TEST_ASSERT_EQUAL_UINT8(7, read.speaker_volume);
}

static void any_bytes_give_values_that_are_taken() {
    std::mt19937 random(7);
    for (unsigned round = 0; round < 20000; ++round) {
        std::vector<uint8_t> blob(random() % rrc::kBlobMax);
        for (uint8_t &byte : blob) {
            byte = static_cast<uint8_t>(random() % (round % 2 == 0 ? 256 : 12));  // Small ones look like tags
        }
        rrc::CommonSettings common;
        rrc::decode_common(blob, common);
        TEST_ASSERT_LESS_THAN(rrc::kProfiles, common.selected_profile);
        for (size_t i = 0; i < rrc::kSettings; ++i) {
            const auto setting = static_cast<rrc::Setting>(i);
            TEST_ASSERT_TRUE(rrc::setting_range(setting).holds(rrc::setting_value(common, setting)));
        }
        rrc::StoredProfile profile;
        rrc::decode_profile(blob, profile);
        TEST_ASSERT_TRUE(rrc::valid_profile(profile.profile));
        TEST_ASSERT_EQUAL_CHAR(0, profile.password.back());
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(common_settings_come_back);
    RUN_TEST(the_longest_profile_comes_back_and_fits);
    RUN_TEST(nothing_stored_leaves_the_defaults);
    RUN_TEST(cut_off_data_gives_the_whole_items_before_the_cut);
    RUN_TEST(data_from_before_the_sidetone_pitch_gives_the_radios);
    RUN_TEST(the_sidetone_pitch_is_two_bytes_under_its_own_tag);
    RUN_TEST(data_from_before_the_sidetone_to_pc_has_it_off);
    RUN_TEST(data_from_before_the_key_jack_has_a_paddle);
    RUN_TEST(data_from_before_full_duplex_mutes_with_ptt_only);
    RUN_TEST(data_from_before_the_pc_volume_has_it_as_it_comes);
    RUN_TEST(a_value_out_of_range_falls_back_alone);
    RUN_TEST(a_text_that_is_not_taken_falls_back_alone);
    RUN_TEST(a_newer_version_still_gives_what_is_known);
    RUN_TEST(any_bytes_give_values_that_are_taken);
    return UNITY_END();
}
