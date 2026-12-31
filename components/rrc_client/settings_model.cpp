#include "settings_model.h"

#include <algorithm>
#include <cstring>

namespace rrc {
namespace {

int nearest(Setting setting, int value) {
    const SettingRange range = setting_range(setting);
    const int inside = std::clamp<int>(value, range.min, range.max);
    return range.min + (inside - range.min + range.step / 2) / range.step * range.step;
}

// Terminated, and no character that is a control character or one of `banned`
template <size_t N>
bool plain(const std::array<char, N> &text, std::string_view banned = {}) {
    for (const char c : text) {
        if (c == '\0') {
            return true;
        }
        const auto byte = static_cast<uint8_t>(c);
        if (byte < 0x20 || byte == 0x7f || banned.find(c) != std::string_view::npos) {
            return false;
        }
    }
    return false;
}

// Left as it is if the text does not fit
template <size_t N>
void copy_if_it_fits(std::array<char, N> &to, std::string_view from) {
    if (from.size() < N) {
        to = {};
        std::copy(from.begin(), from.end(), to.begin());
    }
}

constexpr int kPercentPerVolumeStep = 100 / 20;

constexpr uint8_t kMinRadioWpm = 4;
constexpr uint8_t kMaxRadioWpm = 60;
constexpr uint8_t kMinKeyerWpm = 10;
constexpr uint8_t kMaxKeyerWpm = 40;
constexpr uint16_t kMinRadioPitchHz = 300;
constexpr uint16_t kMaxRadioPitchHz = 1200;

}  // namespace

bool set_value(CommonSettings &settings, Setting setting, int value) {
    if (static_cast<size_t>(setting) >= kSettings || !setting_range(setting).holds(value)) {
        return false;
    }
    switch (setting) {
    case Setting::kConnectAtStart:
        settings.connect_at_start = value != 0;
        break;
    case Setting::kSpeakerVolume:
        settings.speaker_volume = static_cast<uint8_t>(value);
        break;
    case Setting::kSidetoneVolume:
        settings.sidetone_volume = static_cast<uint8_t>(value);
        break;
    case Setting::kKeyDelayMs:
        settings.key_delay_ms = static_cast<uint8_t>(value);
        break;
    case Setting::kPaddleReverse:
        settings.paddle_reverse = value != 0;
        break;
    case Setting::kMicGainDb:
        settings.mic_gain_db = static_cast<uint8_t>(value);
        break;
    case Setting::kTxLimitS:
        settings.tx_limit_s = static_cast<uint16_t>(value);
        break;
    case Setting::kJitterMs:
        settings.jitter_ms = static_cast<uint8_t>(value);
        break;
    case Setting::kSidetonePitchHz:
        settings.sidetone_pitch_hz = static_cast<uint16_t>(value);
        break;
    case Setting::kSidetoneToPc:
        settings.sidetone_to_pc = static_cast<uint8_t>(value);
        break;
    case Setting::kStraightKey:
        settings.straight_key = value != 0;
        break;
    case Setting::kFullDuplex:
        settings.full_duplex = value != 0;
        break;
    case Setting::kPttOffMuteMs:
        settings.ptt_off_mute_ms = static_cast<uint16_t>(value);
        break;
    case Setting::kPcVolume:
        settings.pc_volume = static_cast<uint8_t>(value);
        break;
    }
    return true;
}

SettingsData default_settings(const SettingsDefaults &defaults) {
    SettingsData data;
    CommonSettings &common = data.common;
    const auto set = [&common](Setting setting, int value) {
        (void)set_value(common, setting, nearest(setting, value));
    };
    const int volume = (std::clamp(defaults.speaker_percent, 0, 100) + kPercentPerVolumeStep / 2) /
                       kPercentPerVolumeStep;
    set(Setting::kConnectAtStart, defaults.connect_at_start);
    set(Setting::kSpeakerVolume, volume);
    set(Setting::kSidetoneVolume, volume);  // As loud as when both were the codec's volume
    set(Setting::kPaddleReverse, defaults.paddle_reverse);
    set(Setting::kMicGainDb, defaults.mic_gain_db);
    set(Setting::kTxLimitS, defaults.tx_limit_s);

    StoredProfile &first = data.profiles[0];
    Profile profile = first.profile;
    copy_if_it_fits(profile.host, defaults.host);
    if (valid_profile(profile)) {
        first.profile = profile;
    }
    profile = first.profile;
    copy_if_it_fits(profile.user, defaults.user);
    if (valid_profile(profile)) {
        first.profile = profile;
    }
    if (valid_password(defaults.password)) {
        copy_if_it_fits(first.password, defaults.password);
    }
    return data;
}

bool valid_profile(const Profile &profile) {
    return plain(profile.name) && plain(profile.host, " ") && plain(profile.user, "\"") && profile.sip_port != 0 &&
           profile.audio_port != 0 && profile.data_port != 0;
}

bool valid_password(std::string_view password) {
    return password.size() <= kPasswordMax && std::all_of(password.begin(), password.end(), [](char c) {
               return static_cast<uint8_t>(c) >= 0x20 && c != 0x7f;
           });
}

bool take_radio_cw(Cw &cw, uint8_t speed_wpm, uint16_t pitch_hz) {
    if ((speed_wpm != 0 && (speed_wpm < kMinRadioWpm || speed_wpm > kMaxRadioWpm)) ||
        (pitch_hz != 0 && (pitch_hz < kMinRadioPitchHz || pitch_hz > kMaxRadioPitchHz))) {
        return false;
    }
    if (speed_wpm != 0) {
        cw.speed_wpm = std::clamp(speed_wpm, kMinKeyerWpm, kMaxKeyerWpm);
    }
    if (pitch_hz != 0) {
        cw.pitch_hz = pitch_hz;
    }
    return true;
}

KeyerSettings keyer_settings(const CommonSettings &settings, const Cw &cw) {
    const bool of_radio = settings.sidetone_pitch_hz == kSidetonePitchOfRadio;
    return {.speed_wpm = cw.speed_wpm,
            .sidetone_hz = of_radio ? cw.pitch_hz : settings.sidetone_pitch_hz,
            .paddle_reverse = settings.paddle_reverse,
            .key_delay_ms = settings.key_delay_ms,
            .straight_key = settings.straight_key};
}

JitterPackets jitter_packets(uint8_t jitter_ms, uint8_t packet_ms) {
    const unsigned start = std::max(jitter_ms / std::max<unsigned>(packet_ms, 1), 1u);
    return {.size = static_cast<uint8_t>(start + (start + 2) / 3), .start = static_cast<uint8_t>(start)};
}

}  // namespace rrc
