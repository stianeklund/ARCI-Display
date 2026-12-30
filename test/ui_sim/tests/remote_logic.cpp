// The rules of the settings of a build with the client of a radio unit, without drawing: what the connection row
// says, which rows can be used, what the editor takes, and what becomes of the password. Passwords here are made up
#include <cstdio>
#include <cstring>
#include <string>

#include "remote_notice.h"
#include "screen.h"
#include "settings/layout.h"
#include "settings/remote_edit.h"
#include "settings/remote_keyboard.h"
#include "settings/section_remote.h"
#include "settings/section_remote_levels.h"
#include "settings/section_waterfall.h"
#include "settings/settings_frame.h"
#include "theme/typography.h"

using namespace ui;

namespace {

int s_failures = 0;

#define CHECK(condition, ...)                          \
    do {                                               \
        if (!(condition)) {                            \
            s_failures++;                              \
            std::printf("FAILED line %d: ", __LINE__); \
            std::printf(__VA_ARGS__);                  \
            std::printf("\n");                         \
        }                                              \
    } while (0)

constexpr RemoteState kStates[] = {RemoteState::Off, RemoteState::Resolving, RemoteState::Calling,
                                   RemoteState::Connected, RemoteState::Error};
constexpr RemoteReason kReasons[] = {
    RemoteReason::None,   RemoteReason::NameNotFound, RemoteReason::NoAnswer,  RemoteReason::Rejected,
    RemoteReason::WrongPassword, RemoteReason::HungUp, RemoteReason::NetworkDown, RemoteReason::AudioLost,
    RemoteReason::Stalled, RemoteReason::TxLimit};

void check_note(const RemoteStatus &status, bool has_host, const char *text, bool alarm) {
    const ConnectionNote note = connection_note(status, has_host);
    CHECK(std::strcmp(note.text, text) == 0 && note.alarm == alarm, "state %d reason %d last %d: \"%s\"%s, not \"%s\"",
          static_cast<int>(status.state), static_cast<int>(status.reason), static_cast<int>(status.last_error),
          note.text, note.alarm ? " in red" : "", text);
}

void test_notes() {
    using enum RemoteState;
    using R = RemoteReason;
    check_note({}, true, "Not connected", false);
    check_note({}, false, "No address, set up the radio unit", false);
    check_note({.last_error = R::WrongPassword}, false, "No address, set up the radio unit", false);
    check_note({.last_error = R::WrongPassword}, true, "Wrong password", true);
    check_note({.last_error = R::NoAnswer}, true, "No answer", true);
    check_note({.state = Resolving}, true, "Looking up the address", false);
    check_note({.state = Calling}, true, "Calling", false);
    check_note({.state = Calling, .last_error = R::NoAnswer}, true, "No answer, calling again", true);
    check_note({.state = Error, .reason = R::NoAnswer, .last_error = R::NoAnswer}, true, "No answer, calling again", true);
    check_note({.state = Error, .reason = R::NameNotFound}, true, "Address not found, trying again", true);
    check_note({.state = Error, .reason = R::NetworkDown}, true, "No network, waiting", true);
    check_note({.state = Connected, .coding_rate_hz = 8000}, true, "Connected, audio 8 kHz", false);
    check_note({.state = Connected, .coding_rate_hz = 12000}, true, "Connected, audio 12 kHz", false);
    check_note({.state = Connected, .coding_rate_hz = 16000}, true, "Connected, audio 16 kHz", false);
    check_note({.state = Connected, .coding_rate_hz = 24000}, true, "Connected, audio 24 kHz", false);
    check_note({.state = Connected}, true, "Connected", false);
    check_note({.state = Connected, .reason = R::AudioLost, .coding_rate_hz = 16000}, true, "Nothing heard, PTT released", true);
    check_note({.state = Connected, .reason = R::TxLimit}, true, "TX time limit, PTT released", true);

    // Every state with every reason says something, and it fits left of the two keys
    const float room = kWidth - 16 - (2 * settings_layout::kUnit + settings_layout::kKeyGap) - settings_layout::kContentX;
    for (const RemoteState state : kStates) {
        for (const RemoteReason reason : kReasons) {
            for (const RemoteStatus &status : {RemoteStatus{.state = state, .reason = reason},
                                               RemoteStatus{.state = state, .last_error = reason}}) {
                for (const bool has_host : {true, false}) {
                    const char *text = connection_note(status, has_host).text;
                    CHECK(text[0] != 0, "state %d reason %d says nothing", static_cast<int>(state), static_cast<int>(reason));
                    CHECK(text_width(text, TextSize::k16, Weight::Medium) <= room, "\"%s\" does not fit", text);
                }
            }
        }
    }
}

// The loss of the radio's sound, said of a call in which all is well
void test_loss_notes() {
    const RemoteStatus call = {.state = RemoteState::Connected, .coding_rate_hz = 16000};
    const auto text = [&](uint16_t permille) { return std::string(connection_note(call, true, permille).text); };
    const struct {
        uint16_t permille;
        const char *said;
    } kTexts[] = {{0, "0 %"},     {1, "0.1 %"},  {3, "0.3 %"},  {10, "1.0 %"},  {99, "9.9 %"},
                  {100, "10 %"},  {104, "10 %"}, {105, "11 %"}, {1000, "100 %"}};
    for (const auto &[permille, said] : kTexts) {
        const std::string wanted = std::string("Connected, audio 16 kHz, ") + said + " lost";
        CHECK(text(permille) == wanted && !connection_note(call, true, permille).alarm, "%d: \"%s\"", permille,
              text(permille).c_str());
    }
    CHECK(std::strcmp(connection_note({.state = RemoteState::Connected}, true, 3).text, "Connected, 0.3 % lost") == 0,
          "without a rate");
    CHECK(std::strcmp(connection_note(call, true).text, "Connected, audio 16 kHz") == 0, "not known");
    CHECK(std::strcmp(connection_note({}, true, 3).text, "Not connected") == 0, "no call");
    CHECK(std::strcmp(connection_note({.state = RemoteState::Connected, .reason = RemoteReason::TxLimit}, true, 3).text,
                      "TX time limit, PTT released") == 0, "why PTT was released goes first");

    RemoteData data;
    data.status = call;
    data.audio_loss = 3;
    const RowValue first = remote_rows(data)[0];
    CHECK(remote_rows(data)[0] == first, "the same number is the same row");
    data.audio_loss = 4;
    const RowValue changed = remote_rows(data)[0];
    CHECK(!(changed == first), "another number is another row");
    data.audio_loss = 3;
    CHECK(!(remote_rows(data)[0] == changed), "and back");

    const float room = kWidth - 16 - (2 * settings_layout::kUnit + settings_layout::kKeyGap) - settings_layout::kContentX;
    for (const uint32_t rate : {0u, 8000u, 12000u, 16000u, 24000u}) {
        for (uint16_t permille = 0; permille <= 1000; permille++) {
            const char *note = connection_note({.state = RemoteState::Connected, .coding_rate_hz = rate}, true, permille).text;
            CHECK(text_width(note, TextSize::k16, Weight::Medium) <= room, "\"%s\" does not fit", note);
        }
    }
}

void test_refused_password() {
    CHECK(must_disconnect({.state = RemoteState::Error, .reason = RemoteReason::WrongPassword}), "a wrong password");
    CHECK(!must_disconnect({.state = RemoteState::Error, .reason = RemoteReason::NoAnswer}), "calls go on");
    CHECK(!must_disconnect({.last_error = RemoteReason::WrongPassword}), "once");
    CHECK(!must_disconnect({.state = RemoteState::Calling, .last_error = RemoteReason::WrongPassword}), "a new try");
}

void test_rows() {
    RemoteData data;
    data.profiles[1] = {.name = "Cabin", .host = "cabin.example.net", .user = "operator"};
    data.selected = 1;
    for (const RemoteState state : kStates) {
        data.status = {.state = state};
        const bool on = state != RemoteState::Off;
        const auto rows = remote_rows(data);
        CHECK(rows[0].value == on, "the switch shows a wanted connection");
        CHECK(rows[1].dead == on && (rows[1].note != nullptr) == on, "the profile is fixed while connected");
        CHECK(rows[2].reason == (on ? Reason::ConnectionOn : Reason::None), "the unit is not edited while connected");
        for (int i = 3; i < 7; i++) CHECK(!rows[i].dead && rows[i].reason == Reason::None, "row %d is always live", i);
        CHECK(message_for(rows).text[0] == 0, "the header says nothing about it");
    }
    const auto rows = remote_rows(data);
    CHECK(rows[1].value == 1 && std::strcmp(rows[1].text, "Cabin") == 0, "the name of the profile");
    CHECK(std::strcmp(rows[2].note, "cabin.example.net") == 0, "the address under the radio unit");
    data.selected = 2;
    const auto empty = remote_rows(data);
    CHECK(std::strcmp(empty[1].text, "") == 0, "no name: the number of the profile is shown");
    CHECK(std::strcmp(empty[2].note, "Not set up") == 0, "a profile without a host");

    const std::span<const RowSpec> specs = remote_page().rows;
    CHECK(specs.size() == 7, "seven rows");
    char text[16];
    specs[6].format(300, text, sizeof text);
    CHECK(std::strcmp(text, "5 min") == 0, "%s", text);
    specs[6].format(90, text, sizeof text);
    CHECK(std::strcmp(text, "1:30 min") == 0, "%s", text);
}

void test_client_rows() {
    RemoteData data;
    data.value(RemoteSetting::SpeakerVolume) = 7;
    data.value(RemoteSetting::SidetoneVolume) = 0;
    data.value(RemoteSetting::SidetonePitchHz) = 600;
    data.value(RemoteSetting::KeyDelayMs) = 80;
    data.value(RemoteSetting::PaddleReverse) = 1;
    data.value(RemoteSetting::StraightKey) = 0;
    const auto cw = cw_client_rows({.sidetone = 5, .speed_wpm = 50, .radio = {.locked = true}}, data);
    const std::span<const RowSpec> specs = cw_client_page(false).rows;
    const auto at = [](CwClientRow row) { return static_cast<size_t>(row); };
    CHECK(specs.size() == 7 && cw_client_rows({}, data).size() == 7 && audio_client_page(false).rows.size() == 10 &&
              audio_client_page(true).rows.size() == 12 && audio_client_rows({}, data).size() == 10,
          "seven rows, and ten and twelve");
    const RowSpec &speed_row = specs[at(CwClientRow::KeyerSpeed)];
    CHECK(std::strcmp(speed_row.label, "Keyer speed") == 0, "%s", speed_row.label);
    CHECK(cw[at(CwClientRow::KeyerSpeed)].value == 50, "a speed above the range is shown as it is");
    CHECK(speed_row.range.min == 10 && speed_row.range.max == 40 && speed_row.range.step == 1, "the range of the keyer");
    char speed[16];
    speed_row.format(20, speed, sizeof speed);
    CHECK(std::strcmp(speed, "20 WPM") == 0, "%s", speed);
    CHECK(cw[at(CwClientRow::Sidetone)].value == 5 && cw[at(CwClientRow::DisplaySidetone)].value == 0 &&
              cw[at(CwClientRow::SidetonePitch)].value == 600 && cw[at(CwClientRow::KeyJack)].value == 1,
          "the settings of the radio and the display");
    CHECK(remote_rows(data)[static_cast<size_t>(RemoteRow::KeyDelay)].value == 80, "the key delay is on the Remote page");
    const RowSpec &pitch = specs[at(CwClientRow::SidetonePitch)];
    CHECK(std::strcmp(pitch.label, "Display pitch") == 0, "after the volume of the sidetone: %s", pitch.label);
    CHECK(pitch.range.min == kRemotePitchOfRadio && pitch.range.min + pitch.range.step == 300 &&
              pitch.range.max == 1000 && pitch.range.step == 50, "the radio's, one step below the fixed pitches");
    char hz[16];
    pitch.format(kRemotePitchOfRadio, hz, sizeof hz);
    CHECK(std::strcmp(hz, "Radio") == 0, "%s", hz);
    pitch.format(600, hz, sizeof hz);
    CHECK(std::strcmp(hz, "600 Hz") == 0, "%s", hz);
    CHECK(cw[at(CwClientRow::KeyerSpeed)].reason == Reason::Locked && cw[at(CwClientRow::Sidetone)].reason == Reason::Locked &&
              cw[at(CwClientRow::DisplaySidetone)].reason == Reason::None,
          "the lock of ARCI is for the radio, not for the display");
    const RowSpec &jack = specs[at(CwClientRow::KeyJack)];
    CHECK(std::strcmp(jack.label, "KEY jack") == 0 && jack.type == RowType::Keys && jack.options.size() == 3 &&
              std::strcmp(jack.options[0], "PADDLE") == 0 && std::strcmp(jack.options[1], "REVERSE") == 0 &&
              std::strcmp(jack.options[2], "STRAIGHT") == 0, "one row over two settings: %s", jack.label);
    for (const auto &[reverse, straight, shown] : {std::array{0, 0, 0}, std::array{1, 0, 1}, std::array{0, 1, 2},
                                                  std::array{1, 1, 2}, std::array{-1, -1, -1}}) {
        RemoteData other;
        other.value(RemoteSetting::PaddleReverse) = reverse;
        other.value(RemoteSetting::StraightKey) = straight;
        const auto rows = cw_client_rows({}, other);
        CHECK(rows[at(CwClientRow::KeyJack)].value == shown, "reverse %d, straight %d shows %d", reverse, straight,
              rows[at(CwClientRow::KeyJack)].value);
    }
    data.usb_sound = true;
    data.value(RemoteSetting::SidetoneToPc) = 14;
    const auto with_pc = cw_client_rows({.speed_wpm = 20}, data);
    const std::span<const RowSpec> usb = cw_client_page(true).rows;
    CHECK(usb.size() == 8 && with_pc.size() == 8, "one row more with the USB sound card");
    const RowSpec &to_pc = usb[at(CwClientRow::SidetoneToPc)];
    CHECK(std::strcmp(to_pc.label, "PC USB sidetone") == 0 && to_pc.type == RowType::Step && to_pc.range.min == 0 &&
              to_pc.range.max == 20 && to_pc.range.step == 1, "a level at the end: %s", to_pc.label);
    char level[16];
    to_pc.format(0, level, sizeof level);
    CHECK(std::strcmp(level, "Off") == 0, "%s", level);
    CHECK(with_pc[at(CwClientRow::SidetoneToPc)].value == 14, "and its value");
    data.usb_sound = false;
    const auto off = cw_client_rows({.speed_wpm = 20, .radio = {.power = false}}, data);
    CHECK(off[0].dead && off[0].reason == Reason::RadioOff && !off[at(CwClientRow::DisplaySidetone)].dead,
          "no speed without the radio");
    data.value(RemoteSetting::PttOffMuteMs) = 150;
    data.value(RemoteSetting::FullDuplex) = 0;
    data.value(RemoteSetting::PcVolume) = 17;
    data.usb_sound = true;
    auto audio = audio_client_rows({.usb_input = 3, .radio = {.power = false}}, data);
    const auto of = [](AudioClientRow row) { return audio_client_list(true).place(row); };
    CHECK(audio[of(AudioClientRow::PcUsbVolume)].value == 17 && !audio[of(AudioClientRow::PcUsbVolume)].dead,
          "the PC's volume is live without the radio");
    const RowSpec &pc_volume = audio_client_page(true).rows[of(AudioClientRow::PcUsbVolume)];
    CHECK(std::strcmp(pc_volume.label, "PC USB volume") == 0 && pc_volume.type == RowType::Step &&
              pc_volume.range.min == 0 && pc_volume.range.max == 20 && pc_volume.range.step == 1, "%s",
          pc_volume.label);
    CHECK(audio[of(AudioClientRow::SpeakerVolume)].value == 7 && !audio[of(AudioClientRow::SpeakerVolume)].dead,
          "the speaker is live without the radio");
    CHECK(audio[of(AudioClientRow::RadioUsbInput)].value == 3 && audio[of(AudioClientRow::PttOffMute)].value == 150 &&
              !audio[of(AudioClientRow::PttOffMute)].dead, "the delay while full duplex is off");
    data.value(RemoteSetting::FullDuplex) = 1;
    audio = audio_client_rows({}, data);
    CHECK(audio[of(AudioClientRow::FullDuplex)].value == 1 && audio[of(AudioClientRow::PttOffMute)].dead,
          "no delay with full duplex");
    // Where the listening filter is heard is the display's own, live without the radio
    CHECK(audio[of(AudioClientRow::ListenSpeaker)].value == 0 && audio[of(AudioClientRow::ListenPcUsb)].value == 1,
          "FILTERED in the speaker and WIDE over USB as they come");
    // The view of SSB stands on the page Waterfall, and also works with the waterfall off
    const auto view_at = static_cast<size_t>(WaterfallRow::ListenView);
    const auto waterfall = waterfall_rows({.waterfall = Waterfall::Off}, true);
    CHECK(waterfall[view_at].value == 1 && !waterfall[view_at].dead, "the view of SSB up to 5 kHz as it comes");
    CHECK(waterfall_rows({.listen_view = ListenView::Voice}, true)[view_at].value == 0, "and up to 3.4 kHz");
    const RowSpec &view = waterfall_page(true).rows[view_at];
    CHECK(view.type == RowType::Keys && view.options.size() == 2 && std::strcmp(view.options[0], "3.4 kHz") == 0 &&
              std::strcmp(view.options[1], "5 kHz") == 0, "%s", view.label);
    audio = audio_client_rows({.radio = {.link = false}, .listen_speaker = ListenSound::Wide,
                               .listen_usb = ListenSound::Filtered}, data);
    CHECK(audio[of(AudioClientRow::ListenSpeaker)].value == 1 && !audio[of(AudioClientRow::ListenSpeaker)].dead &&
              audio[of(AudioClientRow::ListenPcUsb)].value == 0 && !audio[of(AudioClientRow::ListenPcUsb)].dead,
          "as they are set, without a link too");
    const std::span<const RowSpec> heard = audio_client_page(true).rows;
    for (const AudioClientRow row : {AudioClientRow::ListenSpeaker, AudioClientRow::ListenPcUsb}) {
        const RowSpec &spec = heard[of(row)];
        CHECK(spec.type == RowType::Keys && spec.options.size() == 2 && std::strcmp(spec.options[0], "FILTERED") == 0 &&
                  std::strcmp(spec.options[1], "WIDE") == 0, "%s", spec.label);
    }
    // Without the USB sound card the PC's rows are not there, and the others move up
    const AudioClientList without = audio_client_list(false);
    CHECK(without.place(AudioClientRow::PcUsbVolume) == without.count &&
              without.place(AudioClientRow::ListenPcUsb) == without.count, "rows of the PC without the sound card");
    CHECK(audio_client_page(false).left == 5 && audio_client_page(true).left == 7, "rows in the left column");
    // Without the link the radio's rows cannot be changed and the display's own can: so each column has only the one kind
    data.value(RemoteSetting::FullDuplex) = 0;
    for (const bool usb_sound : {false, true}) {
        data.usb_sound = usb_sound;
        const auto rows = audio_client_rows({.radio = {.link = false}}, data);
        for (size_t i = 0; i < rows.size(); i++) {
            const bool of_radio = rows[i].dead || rows[i].reason != Reason::None;
            CHECK(of_radio == (i >= audio_client_page(usb_sound).left), "%s stands in the wrong column",
                  audio_client_page(usb_sound).rows[i].label);
        }
    }
    data.usb_sound = false;
    const auto less = audio_client_rows({.fm_mic_gain = 2}, data);
    CHECK(less[without.place(AudioClientRow::MicGain)].value == data.value(RemoteSetting::MicGainDb) &&
              less[without.place(AudioClientRow::FmMicGain)].value == 2, "each value in its row");
}

void type_all(RemoteDraft &draft, const char *letters) {
    for (const char *letter = letters; *letter != 0; letter++) type_letter(draft, *letter);
}

void test_editor_limits() {
    const RemoteProfile profile = {.name = "Home", .host = "radio.example.net", .user = "operator", .password_set = true};
    RemoteDraft draft = draft_of(3, profile);
    CHECK(draft.index == 3 && draft.field == RemoteField::Address && draft.caret == 17, "starts at the end of the address");

    const struct {
        RemoteField field;
        size_t most;
    } kFields[] = {{RemoteField::Name, kRemoteNameMax}, {RemoteField::Address, kRemoteHostMax},
                   {RemoteField::User, kRemoteUserMax}, {RemoteField::Password, kRemotePasswordMax}};
    for (const auto &[field, most] : kFields) {
        use_field(draft, field, 1000);
        for (int i = 0; i < 40; i++) type_letter(draft, 'x');
        const char *text = field == RemoteField::Name      ? draft.profile.name
                           : field == RemoteField::Address ? draft.profile.host
                           : field == RemoteField::User    ? draft.profile.user
                                                           : draft.password;
        CHECK(std::strlen(text) == most && draft.caret == static_cast<int>(most), "field %d holds %u bytes, not %u",
              static_cast<int>(field), static_cast<unsigned>(std::strlen(text)), static_cast<unsigned>(most));
    }

    CHECK(!allowed_in(RemoteField::Address, ' ') && allowed_in(RemoteField::Name, ' '), "no space in an address");
    CHECK(!allowed_in(RemoteField::User, '"') && allowed_in(RemoteField::Password, '"'), "no quotation mark in a user");
    CHECK(!allowed_in(RemoteField::Name, '\n') && !allowed_in(RemoteField::Password, '\x7f'), "no control characters");
    draft = draft_of(0, {});
    type_all(draft, "a b\tc");
    CHECK(std::strcmp(draft.profile.host, "abc") == 0, "\"%s\"", draft.profile.host);

    // In the middle of a text, also next to a letter of two bytes
    draft = draft_of(0, {.name = "\u00c5s"});
    use_field(draft, RemoteField::Name, 1000);
    move_caret(draft, -1);
    move_caret(draft, -1);
    CHECK(draft.caret == 0, "the caret steps over whole letters");
    move_caret(draft, -1);
    move_caret(draft, 1);
    CHECK(draft.caret == 2, "%d", draft.caret);
    type_letter(draft, 'a');
    erase_letter(draft);
    erase_letter(draft);
    CHECK(std::strcmp(draft.profile.name, "s") == 0 && draft.caret == 0, "\"%s\"", draft.profile.name);
    erase_letter(draft);
    CHECK(std::strcmp(draft.profile.name, "s") == 0, "nothing before the start");
    move_caret(draft, 1);
    move_caret(draft, 1);
    CHECK(draft.caret == 1, "nothing after the end");
}

void test_password() {
    const RemoteProfile stored = {.host = "radio.example.net", .password_set = true};
    RemoteDraft draft = draft_of(0, stored);
    CHECK(draft.new_password() == nullptr, "not changed: the stored one stays");
    CHECK(std::strcmp(shown_password(draft), "********") == 0 && password_note(draft)[0] == 0, "stars for a stored one");
    use_field(draft, RemoteField::Password, 0);
    CHECK(shown_password(draft)[0] == 0 && std::strcmp(password_note(draft), "Empty: the old one stays") == 0,
          "the stored one cannot be shown");
    erase_letter(draft);
    CHECK(draft.new_password() == nullptr, "BKSP on nothing changes nothing");
    type_all(draft, "Made-up 1!");
    CHECK(std::strcmp(shown_password(draft), "Made-up 1!") == 0, "readable while typed");
    CHECK(std::strcmp(password_note(draft), "Up to 10 characters") == 0, "%s", password_note(draft));
    CHECK(draft.new_password() != nullptr && std::strcmp(draft.new_password(), "Made-up 1!") == 0, "the new one");
    use_field(draft, RemoteField::User, 0);
    CHECK(std::strcmp(shown_password(draft), "********") == 0, "stars again");
    use_field(draft, RemoteField::Password, 2);
    CHECK(draft.caret == 10, "the caret of a password goes to its end");
    for (int i = 0; i < 10; i++) erase_letter(draft);
    CHECK(draft.new_password() == nullptr, "all erased: the stored one stays");

    draft = draft_of(0, {});
    CHECK(shown_password(draft)[0] == 0, "no stars without a password");
    use_field(draft, RemoteField::Password, 0);
    CHECK(std::strcmp(password_note(draft), "Up to 10 characters") == 0, "%s", password_note(draft));
}

void test_shift_is_for_one_letter() {
    RemoteDraft draft = draft_of(0, {});
    use_field(draft, RemoteField::Name, 0);
    draft.layer = KeyboardLayer::Upper;
    type_letter(draft, 'H');
    CHECK(draft.layer == KeyboardLayer::Lower, "small letters after a capital");
    draft.layer = KeyboardLayer::Symbols;
    type_letter(draft, '#');
    CHECK(draft.layer == KeyboardLayer::Symbols, "the signs stay");
    use_field(draft, RemoteField::Address, 0);
    draft.layer = KeyboardLayer::Upper;
    type_letter(draft, ' ');
    erase_letter(draft);
    move_caret(draft, 1);
    CHECK(draft.layer == KeyboardLayer::Upper, "nothing was typed, so the capital is still to come");
}

// Every printable character of ASCII can be typed, with the space on the key that is SHIFT among the letters
void test_keyboard_has_all_characters() {
    std::string typed = " ";
    for (const KeyboardLayer layer : {KeyboardLayer::Lower, KeyboardLayer::Upper, KeyboardLayer::Symbols}) {
        for (int i = 0; i < RemoteKeyboard::letter_count(layer); i++) typed += RemoteKeyboard::letter(layer, i);
    }
    for (char letter = ' '; letter <= '~'; letter++) CHECK(typed.find(letter) != std::string::npos, "'%c' is missing", letter);
}

}  // namespace

// The mark on the main screen: the call is wanted but down
void test_remote_lost() {
    using enum RemoteState;
    static_assert(!remote_lost({}));
    for (const RemoteReason reason : kReasons) {
        for (const RemoteReason last : kReasons) {
            const auto lost = [&](RemoteState state) {
                return remote_lost({.state = state, .reason = reason, .last_error = last});
            };
            const bool again = last != RemoteReason::None, silent = reason == RemoteReason::AudioLost;
            CHECK(!lost(Off), "no call is wanted, reason %d", static_cast<int>(reason));
            CHECK(lost(Error), "after a fault, reason %d", static_cast<int>(reason));
            CHECK(lost(Resolving) == again && lost(Calling) == again, "only after a fault, last %d", static_cast<int>(last));
            CHECK(lost(Connected) == silent, "a call is up, reason %d", static_cast<int>(reason));
        }
    }
}

void expect_message(RemoteNotice &notice, const RemoteStatus &status, const char *text) {
    const char *told = notice.take(status);
    CHECK(text == nullptr ? told == nullptr : told != nullptr && std::strcmp(told, text) == 0,
          "state %d reason %d: \"%s\", not \"%s\"", static_cast<int>(status.state), static_cast<int>(status.reason),
          told == nullptr ? "" : told, text == nullptr ? "" : text);
}

void test_messages() {
    using enum RemoteState;
    using R = RemoteReason;
    constexpr struct {
        R reason;
        const char *text;
    } kTexts[] = {{R::NameNotFound, "NAME NOT FOUND"}, {R::NoAnswer, "NO ANSWER"},   {R::Rejected, "REJECTED"},
                  {R::WrongPassword, "WRONG PASSWORD"}, {R::HungUp, "RADIO UNIT HUNG UP"},
                  {R::NetworkDown, "NO NETWORK"},       {R::AudioLost, "NOTHING HEARD"}, {R::None, nullptr},
                  {R::Stalled, nullptr},                {R::TxLimit, nullptr}};
    for (const auto &[reason, text] : kTexts) {
        RemoteNotice notice;
        expect_message(notice, {.state = Error, .reason = reason}, text);
    }

    RemoteNotice notice;
    const RemoteStatus good = {.state = Connected};
    expect_message(notice, {}, nullptr);
    expect_message(notice, {.state = Calling}, nullptr);
    expect_message(notice, {.state = Error, .reason = R::NoAnswer, .last_error = R::NoAnswer}, "NO ANSWER");
    // The client calls again and again
    expect_message(notice, {.state = Calling, .reason = R::NoAnswer, .last_error = R::NoAnswer}, nullptr);
    expect_message(notice, {.state = Resolving, .last_error = R::NoAnswer}, nullptr);
    expect_message(notice, {.state = Error, .reason = R::NoAnswer, .last_error = R::NoAnswer}, nullptr);
    expect_message(notice, {.state = Error, .reason = R::NetworkDown}, "NO NETWORK");
    expect_message(notice, good, nullptr);
    expect_message(notice, {.state = Error, .reason = R::NetworkDown}, "NO NETWORK");

    // A wrong password ends the connection at once
    const RemoteStatus refused = {.state = Error, .reason = R::WrongPassword, .last_error = R::WrongPassword};
    expect_message(notice, refused, "WRONG PASSWORD");
    expect_message(notice, {.last_error = R::WrongPassword}, nullptr);
    expect_message(notice, {.state = Calling}, nullptr);
    expect_message(notice, refused, "WRONG PASSWORD");

    const RemoteStatus silent = {.state = Connected, .reason = R::AudioLost, .last_error = R::AudioLost};
    expect_message(notice, silent, "NOTHING HEARD");
    expect_message(notice, silent, nullptr);
    expect_message(notice, {.state = Connected, .last_error = R::AudioLost}, nullptr);
    expect_message(notice, silent, "NOTHING HEARD");
}

int main() {
    test_remote_lost();
    test_messages();
    start_display();
    test_notes();
    test_loss_notes();
    test_refused_password();
    test_rows();
    test_client_rows();
    test_editor_limits();
    test_password();
    test_shift_is_for_one_letter();
    test_keyboard_has_all_characters();
    std::printf(s_failures == 0 ? "OK\n" : "%d failures\n", s_failures);
    return s_failures == 0 ? 0 : 1;
}
