#include "settings/section_remote.h"

#include <cstdio>
#include <cstring>

namespace ui {
namespace {

constexpr const char *kOffOn[] = {"OFF", "ON"};
// A profile without a name is shown by its number
constexpr const char *kNumbered[kRemoteProfiles] = {"Profile 1", "Profile 2", "Profile 3", "Profile 4", "Profile 5"};
constexpr const char *kEdit[] = {"EDIT"};

void format_ms(int value, char *out, size_t size) { std::snprintf(out, size, "%d ms", value); }

void format_minutes(int seconds, char *out, size_t size) {
    if (seconds % 60 == 0) std::snprintf(out, size, "%d min", seconds / 60);
    else std::snprintf(out, size, "%d:%02d min", seconds / 60, seconds % 60);  // Set elsewhere in half minutes
}

// In the order of RemoteRow
constexpr RowSpec kRows[] = {
    {.label = "Connection", .options = kOffOn, .first_is_off = true, .touch_only = true},
    {.label = "Profile", .type = RowType::List, .options = kNumbered, .touch_only = true},
    {.label = "Radio unit", .type = RowType::Button, .options = kEdit, .touch_only = true},
    {.label = "Connect at start", .options = kOffOn, .first_is_off = true},
    {.label = "RX jitter delay", .note = "Radio's sound, from the next connection", .type = RowType::Step,
     .range = remote_range(RemoteSetting::JitterMs), .format = format_ms},
    {.label = "Key delay", .note = "Longer for an uneven network", .type = RowType::Step,
     .range = remote_range(RemoteSetting::KeyDelayMs), .format = format_ms},
    {.label = "TX time limit", .note = "Releases PTT", .type = RowType::Step,
     .range = remote_range(RemoteSetting::TxLimitS), .format = format_minutes},
};

const char *connected_text(uint32_t coding_rate_hz) {
    switch (coding_rate_hz) {
        case 8000: return "Connected, audio 8 kHz";
        case 12000: return "Connected, audio 12 kHz";
        case 16000: return "Connected, audio 16 kHz";
        case 24000: return "Connected, audio 24 kHz";
        default: return "Connected";
    }
}

// One place for the text, so that nothing is allocated. The version tells the row when to draw it again
ConnectionNote with_loss(const char *connected, uint16_t permille) {
    static char text[48];
    static uint32_t version = 0;
    char next[sizeof text];
    if (permille == 0) std::snprintf(next, sizeof next, "%s, 0 %% lost", connected);
    else if (permille < 100) std::snprintf(next, sizeof next, "%s, %d.%d %% lost", connected, permille / 10, permille % 10);
    else std::snprintf(next, sizeof next, "%s, %d %% lost", connected, (permille + 5) / 10);
    if (std::strcmp(next, text) != 0) {
        std::memcpy(text, next, sizeof text);
        version++;
    }
    return {.text = text, .version = version};
}

// While a connection is wanted and there is no call
const char *trying_again_text(RemoteReason reason) {
    switch (reason) {
        case RemoteReason::None: break;
        case RemoteReason::NameNotFound: return "Address not found, trying again";
        case RemoteReason::NoAnswer: return "No answer, calling again";
        case RemoteReason::Rejected: return "Rejected, calling again";
        case RemoteReason::WrongPassword: return "Wrong password";
        case RemoteReason::HungUp: return "Radio unit hung up, calling again";
        case RemoteReason::NetworkDown: return "No network, waiting";
        case RemoteReason::AudioLost: return "Nothing heard, calling again";
        case RemoteReason::Stalled: return "Display stalled, calling again";
        case RemoteReason::TxLimit: return "TX time limit, calling again";
    }
    return "Calling";
}

// In a call, when PTT had to be released
const char *released_text(RemoteReason reason) {
    switch (reason) {
        case RemoteReason::AudioLost: return "Nothing heard, PTT released";
        case RemoteReason::Stalled: return "Display stalled, PTT released";
        case RemoteReason::TxLimit: return "TX time limit, PTT released";
        default: return trying_again_text(reason);  // The client gives no other reason in a call
    }
}

// The connection is off, and this is why it ended
const char *ended_text(RemoteReason reason) {
    switch (reason) {
        case RemoteReason::None: break;
        case RemoteReason::NameNotFound: return "Address not found";
        case RemoteReason::NoAnswer: return "No answer";
        case RemoteReason::Rejected: return "Rejected";
        case RemoteReason::WrongPassword: return "Wrong password";
        case RemoteReason::HungUp: return "Radio unit hung up";
        case RemoteReason::NetworkDown: return "No network";
        case RemoteReason::AudioLost: return "Nothing heard";
        case RemoteReason::Stalled: return "Display stalled";
        case RemoteReason::TxLimit: return "TX time limit";
    }
    return "Not connected";
}

}  // namespace

ConnectionNote connection_note(const RemoteStatus &status, bool has_host, std::optional<uint16_t> audio_loss) {
    const bool failed = status.last_error != RemoteReason::None;
    switch (status.state) {
        case RemoteState::Off:
            if (!has_host) return {"No address, set up the radio unit"};
            return {ended_text(status.last_error), failed};
        case RemoteState::Resolving:
            if (!failed) return {"Looking up the address"};
            break;
        case RemoteState::Calling:
            if (!failed) return {"Calling"};
            break;
        case RemoteState::Connected:
            if (status.reason == RemoteReason::None) {
                const char *connected = connected_text(status.coding_rate_hz);
                if (audio_loss) return with_loss(connected, *audio_loss);
                return {connected};
            }
            return {released_text(status.reason), true};
        case RemoteState::Error: break;
    }
    // Between two calls, and in a call that follows one that failed
    const RemoteReason reason = status.reason != RemoteReason::None ? status.reason : status.last_error;
    return {trying_again_text(reason), reason != RemoteReason::None};
}

PageSpec remote_page() { return {kRows, {"CONNECTION", "TIMING"}, 4}; }

std::array<RowValue, 7> remote_rows(const RemoteData &data) {
    const bool on = data.status.wanted();
    const bool known = data.selected >= 0 && data.selected < kRemoteProfiles;
    const RemoteProfile &profile = data.profiles[known ? data.selected : 0];
    const ConnectionNote note = connection_note(data.status, profile.host[0] != 0, data.audio_loss);
    return {{
        {.value = on, .note = note.text, .note_version = note.version, .alarm = note.alarm},
        {.value = data.selected, .text = profile.name, .note = on ? "Connection must be off" : nullptr, .dead = on},
        {.note = profile.host[0] != 0 ? profile.host : "Not set up",
         .reason = on ? Reason::ConnectionOn : Reason::None},
        {.value = data.value(RemoteSetting::ConnectAtStart)},
        {.value = data.value(RemoteSetting::JitterMs)},
        {.value = data.value(RemoteSetting::KeyDelayMs)},
        {.value = data.value(RemoteSetting::TxLimitS)},
    }};
}

}  // namespace ui
