#include "settings_codec.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace rrc {
namespace {

// Tags of the common settings: the selected profile, then one for each Setting in its order
constexpr uint8_t kSelectedTag = 1;
constexpr uint8_t kFirstSettingTag = 2;

enum class ProfileTag : uint8_t { kName = 1, kHost, kUser, kPassword, kSipPort, kAudioPort, kDataPort };

constexpr size_t value_bytes(Setting setting) {
    return setting_range(setting).max > UINT8_MAX ? 2 : 1;
}

class Writer {
public:
    explicit Writer(std::span<uint8_t> out) : out_(out) { put(kSettingsVersion); }

    void item(uint8_t tag, std::span<const uint8_t> value) {
        put(tag);
        put(static_cast<uint8_t>(value.size()));
        for (const uint8_t byte : value) {
            put(byte);
        }
    }

    void number(uint8_t tag, uint16_t value, size_t bytes) {
        const std::array<uint8_t, 2> little{static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8)};
        item(tag, std::span(little).first(bytes));
    }

    template <size_t N>
    void text(ProfileTag tag, const std::array<char, N> &value) {
        const size_t length = strnlen(value.data(), N - 1);
        item(static_cast<uint8_t>(tag), {reinterpret_cast<const uint8_t *>(value.data()), length});
    }

    size_t length() const { return used_ <= out_.size() ? used_ : 0; }

private:
    void put(uint8_t byte) {
        if (used_ < out_.size()) {
            out_[used_] = byte;
        }
        ++used_;
    }

    std::span<uint8_t> out_;
    size_t used_ = 0;
};

// Calls `take` for each whole item after the version
template <typename Take>
void for_each_item(std::span<const uint8_t> blob, Take take) {
    for (size_t at = 1; at + 2 <= blob.size() && at + 2 + blob[at + 1] <= blob.size(); at += 2 + blob[at + 1]) {
        take(blob[at], blob.subspan(at + 2, blob[at + 1]));
    }
}

uint16_t number_of(std::span<const uint8_t> value) {
    return static_cast<uint16_t>(value[0] | (value.size() > 1 ? value[1] << 8 : 0));
}

// False if it does not fit or holds a zero
template <size_t N>
bool text_of(std::span<const uint8_t> value, std::array<char, N> &text) {
    if (value.size() >= N || std::find(value.begin(), value.end(), uint8_t{0}) != value.end()) {
        return false;
    }
    text = {};
    std::copy(value.begin(), value.end(), text.begin());
    return true;
}

}  // namespace

size_t encode_common(const CommonSettings &settings, std::span<uint8_t> out) {
    Writer writer(out);
    writer.number(kSelectedTag, settings.selected_profile, 1);
    for (size_t i = 0; i < kSettings; ++i) {
        const auto setting = static_cast<Setting>(i);
        writer.number(static_cast<uint8_t>(kFirstSettingTag + i),
                      static_cast<uint16_t>(setting_value(settings, setting)), value_bytes(setting));
    }
    return writer.length();
}

size_t encode_profile(const StoredProfile &profile, std::span<uint8_t> out) {
    Writer writer(out);
    writer.text(ProfileTag::kName, profile.profile.name);
    writer.text(ProfileTag::kHost, profile.profile.host);
    writer.text(ProfileTag::kUser, profile.profile.user);
    writer.text(ProfileTag::kPassword, profile.password);
    writer.number(static_cast<uint8_t>(ProfileTag::kSipPort), profile.profile.sip_port, 2);
    writer.number(static_cast<uint8_t>(ProfileTag::kAudioPort), profile.profile.audio_port, 2);
    writer.number(static_cast<uint8_t>(ProfileTag::kDataPort), profile.profile.data_port, 2);
    return writer.length();
}

void decode_common(std::span<const uint8_t> blob, CommonSettings &settings) {
    for_each_item(blob, [&settings](uint8_t tag, std::span<const uint8_t> value) {
        if (tag == kSelectedTag) {
            if (value.size() == 1 && value[0] < kProfiles) {
                settings.selected_profile = value[0];
            }
        } else if (tag >= kFirstSettingTag && tag < kFirstSettingTag + kSettings) {
            const auto setting = static_cast<Setting>(tag - kFirstSettingTag);
            if (value.size() == value_bytes(setting)) {
                (void)set_value(settings, setting, number_of(value));  // A value that is not taken changes nothing
            }
        }
    });
}

void decode_profile(std::span<const uint8_t> blob, StoredProfile &stored) {
    for_each_item(blob, [&stored](uint8_t tag, std::span<const uint8_t> value) {
        Profile profile = stored.profile;
        bool ok = false;
        switch (static_cast<ProfileTag>(tag)) {
        case ProfileTag::kName:
            ok = text_of(value, profile.name);
            break;
        case ProfileTag::kHost:
            ok = text_of(value, profile.host);
            break;
        case ProfileTag::kUser:
            ok = text_of(value, profile.user);
            break;
        case ProfileTag::kPassword: {
            std::array<char, kPasswordMax + 1> password{};
            if (text_of(value, password) && valid_password(password.data())) {
                stored.password = password;
            }
            break;
        }
        case ProfileTag::kSipPort:
        case ProfileTag::kAudioPort:
        case ProfileTag::kDataPort:
            if (value.size() == 2) {
                uint16_t &port = static_cast<ProfileTag>(tag) == ProfileTag::kSipPort     ? profile.sip_port
                                 : static_cast<ProfileTag>(tag) == ProfileTag::kAudioPort ? profile.audio_port
                                                                                          : profile.data_port;
                port = number_of(value);
                ok = true;
            }
            break;
        }
        if (ok && valid_profile(profile)) {
            stored.profile = profile;
        }
    });
}

}  // namespace rrc
