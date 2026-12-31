// The rules: no other radio while connected, and only what changed is written
#include <array>
#include <cstring>

#include "settings_book.h"
#include "unity.h"

using rrc::ClientState;
using rrc::Setting;
using rrc::SettingsResult;

namespace {

using Blob = std::array<uint8_t, rrc::kBlobMax>;

rrc::SettingsData with_profile_1() {
    return rrc::default_settings({.host = "10.0.0.2", .user = "1258", .password = "made-up"});
}

rrc::ProfileUpdate profile(const char *host, const char *password = nullptr) {
    rrc::ProfileUpdate update;
    std::strncpy(update.profile.host.data(), host, update.profile.host.size() - 1);
    update.password = password;
    return update;
}

// Writes what the book wants written, returns which blobs that were
unsigned write_all(rrc::SettingsBook &book, std::array<Blob, rrc::SettingsBook::kBlobs> &flash,
                   std::array<size_t, rrc::SettingsBook::kBlobs> &lengths) {
    unsigned written = 0;
    for (size_t i = 0; i < rrc::SettingsBook::kBlobs; ++i) {
        Blob blob{};
        size_t length = 0;
        if (book.unwritten(i, blob, length)) {
            flash[i] = blob;
            lengths[i] = length;
            book.written(i, {blob.data(), length});
            written |= 1u << i;
        }
    }
    return written;
}

}  // namespace

void setUp() {}
void tearDown() {}

static void nothing_is_written_until_something_changes() {
    rrc::SettingsBook book(with_profile_1());
    std::array<Blob, rrc::SettingsBook::kBlobs> flash{};
    std::array<size_t, rrc::SettingsBook::kBlobs> lengths{};
    TEST_ASSERT_EQUAL_UINT(0, write_all(book, flash, lengths));
    TEST_ASSERT_TRUE(book.set(Setting::kSpeakerVolume, 3) == SettingsResult::kOk);
    TEST_ASSERT_EQUAL_UINT(1u << 0, write_all(book, flash, lengths));
    TEST_ASSERT_TRUE(book.set(Setting::kSpeakerVolume, 3) == SettingsResult::kOk);
    TEST_ASSERT_EQUAL_UINT(0, write_all(book, flash, lengths));
    // Changed and changed back before the write
    TEST_ASSERT_TRUE(book.set(Setting::kSpeakerVolume, 4) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.set(Setting::kSpeakerVolume, 3) == SettingsResult::kOk);
    TEST_ASSERT_EQUAL_UINT(0, write_all(book, flash, lengths));
}

static void what_was_written_is_read_at_the_next_start() {
    rrc::SettingsBook book(with_profile_1());
    std::array<Blob, rrc::SettingsBook::kBlobs> flash{};
    std::array<size_t, rrc::SettingsBook::kBlobs> lengths{};
    TEST_ASSERT_TRUE(book.set(Setting::kJitterMs, 100) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.set(Setting::kSidetonePitchHz, 600) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.set(Setting::kSidetoneToPc, 9) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.set(Setting::kFullDuplex, 1) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.set(Setting::kPttOffMuteMs, 350) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.set(Setting::kPcVolume, 11) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.write_profile(4, profile("main.example", "secret-x"), ClientState::kIdle) ==
                     SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.select_profile(4, ClientState::kIdle) == SettingsResult::kOk);
    TEST_ASSERT_EQUAL_UINT((1u << 0) | (1u << 5), write_all(book, flash, lengths));

    rrc::SettingsBook next(with_profile_1());
    for (size_t i = 0; i < rrc::SettingsBook::kBlobs; ++i) {
        next.load(i, {flash[i].data(), lengths[i]});
    }
    TEST_ASSERT_EQUAL_UINT8(100, next.data().common.jitter_ms);
    TEST_ASSERT_EQUAL_UINT16(600, next.data().common.sidetone_pitch_hz);
    TEST_ASSERT_EQUAL_UINT8(9, next.data().common.sidetone_to_pc);
    TEST_ASSERT_TRUE(next.data().common.full_duplex);
    TEST_ASSERT_EQUAL_UINT16(350, next.data().common.ptt_off_mute_ms);
    TEST_ASSERT_EQUAL_UINT8(11, next.data().common.pc_volume);
    TEST_ASSERT_EQUAL_UINT8(4, next.data().common.selected_profile);
    TEST_ASSERT_EQUAL_STRING("main.example", next.data().profiles[4].profile.host.data());
    TEST_ASSERT_EQUAL_STRING("secret-x", next.data().profiles[4].password.data());
    TEST_ASSERT_EQUAL_STRING("10.0.0.2", next.data().profiles[0].profile.host.data());  // Still the option
    TEST_ASSERT_EQUAL_UINT(0, write_all(next, flash, lengths));
}

static void the_password_is_told_only_as_set_or_not_and_stays_unless_given() {
    rrc::SettingsBook book(with_profile_1());
    TEST_ASSERT_TRUE(book.read_profile(0).password_set);
    TEST_ASSERT_FALSE(book.read_profile(1).password_set);
    TEST_ASSERT_TRUE(book.write_profile(0, profile("10.0.0.3"), ClientState::kIdle) == SettingsResult::kOk);
    TEST_ASSERT_EQUAL_STRING("made-up", book.data().profiles[0].password.data());
    TEST_ASSERT_TRUE(book.write_profile(0, profile("10.0.0.3", "other"), ClientState::kIdle) == SettingsResult::kOk);
    TEST_ASSERT_EQUAL_STRING("other", book.data().profiles[0].password.data());
    TEST_ASSERT_TRUE(book.write_profile(0, profile("10.0.0.3", ""), ClientState::kIdle) == SettingsResult::kOk);
    TEST_ASSERT_FALSE(book.read_profile(0).password_set);
}

static void no_profile_is_changed_while_connected() {
    rrc::SettingsBook book(with_profile_1());
    for (const ClientState state :
         {ClientState::kResolving, ClientState::kCalling, ClientState::kInCall, ClientState::kError}) {
        TEST_ASSERT_TRUE(book.write_profile(0, profile("elsewhere"), state) == SettingsResult::kInUse);
        TEST_ASSERT_TRUE(book.write_profile(2, profile("elsewhere"), state) == SettingsResult::kInUse);
        TEST_ASSERT_TRUE(book.select_profile(1, state) == SettingsResult::kInUse);
    }
    TEST_ASSERT_EQUAL_STRING("10.0.0.2", book.data().profiles[0].profile.host.data());
    TEST_ASSERT_EQUAL_UINT8(0, book.data().common.selected_profile);
    // The common settings can be changed then
    TEST_ASSERT_TRUE(book.set(Setting::kSidetoneVolume, 1) == SettingsResult::kOk);
}

static void a_connect_request_counts_before_the_status_shows_it() {
    rrc::SettingsBook book(with_profile_1());
    book.connect_requested();
    book.connect_requested();
    TEST_ASSERT_TRUE(book.select_profile(1, ClientState::kIdle) == SettingsResult::kInUse);
    book.connect_done();
    TEST_ASSERT_TRUE(book.select_profile(1, ClientState::kIdle) == SettingsResult::kInUse);
    book.connect_done();
    TEST_ASSERT_TRUE(book.select_profile(1, ClientState::kIdle) == SettingsResult::kOk);
}

static void what_is_not_taken() {
    rrc::SettingsBook book(with_profile_1());
    TEST_ASSERT_TRUE(book.set(Setting::kTxLimitS, 45) == SettingsResult::kInvalid);
    TEST_ASSERT_TRUE(book.select_profile(5, ClientState::kIdle) == SettingsResult::kInvalid);
    TEST_ASSERT_TRUE(book.write_profile(5, profile("x"), ClientState::kIdle) == SettingsResult::kInvalid);
    TEST_ASSERT_TRUE(book.write_profile(0, profile("a b"), ClientState::kIdle) == SettingsResult::kInvalid);
    TEST_ASSERT_TRUE(book.write_profile(0, profile("x", "much too long"), ClientState::kIdle) ==
                     SettingsResult::kInvalid);
    TEST_ASSERT_EQUAL_STRING("10.0.0.2", book.data().profiles[0].profile.host.data());
    TEST_ASSERT_EQUAL_STRING("made-up", book.data().profiles[0].password.data());
}

static void a_call_gets_the_selected_profile() {
    rrc::SettingsBook book(with_profile_1());
    rrc::ProfileUpdate update = profile("main.example", "secret-x");
    std::strcpy(update.profile.user.data(), "operator");
    update.profile.sip_port = 5060;
    TEST_ASSERT_TRUE(book.write_profile(1, update, ClientState::kIdle) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.set(Setting::kJitterMs, 100) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.set(Setting::kTxLimitS, 60) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.set(Setting::kFullDuplex, 1) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.set(Setting::kPttOffMuteMs, 200) == SettingsResult::kOk);

    rrc::ClientSettings settings;
    settings.transmit = true;  // Of the build: stays
    TEST_ASSERT_TRUE(book.fill(settings));
    TEST_ASSERT_EQUAL_STRING("10.0.0.2", settings.host.data());

    TEST_ASSERT_TRUE(book.select_profile(1, ClientState::kIdle) == SettingsResult::kOk);
    TEST_ASSERT_TRUE(book.fill(settings));
    TEST_ASSERT_EQUAL_STRING("main.example", settings.host.data());
    TEST_ASSERT_EQUAL_STRING("operator", settings.user.data());
    TEST_ASSERT_EQUAL_STRING("secret-x", settings.password.data());
    TEST_ASSERT_EQUAL_UINT16(5060, settings.sip_port);
    TEST_ASSERT_EQUAL_UINT16(60, settings.tx_limit_s);
    TEST_ASSERT_TRUE(settings.full_duplex);
    TEST_ASSERT_EQUAL_UINT16(200, settings.ptt_off_mute_ms);
    TEST_ASSERT_EQUAL_UINT8(5, settings.jitter_start);
    TEST_ASSERT_EQUAL_UINT8(7, settings.jitter_size);
    TEST_ASSERT_TRUE(settings.transmit);

    TEST_ASSERT_TRUE(book.select_profile(2, ClientState::kIdle) == SettingsResult::kOk);
    TEST_ASSERT_FALSE(book.profile_set());
    TEST_ASSERT_FALSE(book.fill(settings));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(nothing_is_written_until_something_changes);
    RUN_TEST(what_was_written_is_read_at_the_next_start);
    RUN_TEST(the_password_is_told_only_as_set_or_not_and_stays_unless_given);
    RUN_TEST(no_profile_is_changed_while_connected);
    RUN_TEST(a_connect_request_counts_before_the_status_shows_it);
    RUN_TEST(what_is_not_taken);
    RUN_TEST(a_call_gets_the_selected_profile);
    return UNITY_END();
}
