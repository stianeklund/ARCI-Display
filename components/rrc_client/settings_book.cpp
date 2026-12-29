#include "settings_book.h"

#include <algorithm>

namespace rrc {

SettingsBook::SettingsBook(const SettingsData &defaults) : data_(defaults) {
    for (size_t i = 0; i < kBlobs; ++i) {
        stored_[i].length = encode(data_, i, stored_[i].bytes);
    }
}

size_t SettingsBook::encode(const SettingsData &data, size_t blob, std::span<uint8_t> out) const {
    return blob == 0 ? encode_common(data.common, out) : encode_profile(data.profiles[blob - 1], out);
}

void SettingsBook::load(size_t blob, std::span<const uint8_t> data) {
    if (blob >= kBlobs || data.empty()) {
        return;
    }
    if (blob == 0) {
        decode_common(data, data_.common);
    } else {
        decode_profile(data, data_.profiles[blob - 1]);
    }
    written(blob, data);
}

Profile SettingsBook::read_profile(size_t index) const {
    Profile profile = data_.profiles[index].profile;
    profile.password_set = data_.profiles[index].password.front() != '\0';
    return profile;
}

bool SettingsBook::profile_set() const {
    return !data_.profiles[data_.common.selected_profile].profile.empty();
}

SettingsResult SettingsBook::set(Setting setting, int value) {
    return set_value(data_.common, setting, value) ? SettingsResult::kOk : SettingsResult::kInvalid;
}

SettingsResult SettingsBook::write_profile(size_t index, const ProfileUpdate &update, ClientState state) {
    if (index >= kProfiles || !valid_profile(update.profile) ||
        (update.password != nullptr && !valid_password(update.password))) {
        return SettingsResult::kInvalid;
    }
    if (in_use(state)) {
        return SettingsResult::kInUse;
    }
    StoredProfile &stored = data_.profiles[index];
    stored.profile = update.profile;
    stored.profile.password_set = false;
    if (update.password != nullptr) {
        const std::string_view password = update.password;
        stored.password = {};
        std::copy(password.begin(), password.end(), stored.password.begin());
    }
    return SettingsResult::kOk;
}

SettingsResult SettingsBook::select_profile(size_t index, ClientState state) {
    if (index >= kProfiles) {
        return SettingsResult::kInvalid;
    }
    if (in_use(state)) {
        return SettingsResult::kInUse;
    }
    data_.common.selected_profile = static_cast<uint8_t>(index);
    return SettingsResult::kOk;
}

bool SettingsBook::fill(ClientSettings &settings) const {
    if (!profile_set()) {
        return false;
    }
    const StoredProfile &stored = data_.profiles[data_.common.selected_profile];
    settings.host = stored.profile.host;
    settings.user = stored.profile.user;
    settings.password = stored.password;
    settings.sip_port = stored.profile.sip_port;
    settings.audio_port = stored.profile.audio_port;
    settings.data_port = stored.profile.data_port;
    settings.tx_limit_s = data_.common.tx_limit_s;
    settings.full_duplex = data_.common.full_duplex;
    settings.ptt_off_mute_ms = data_.common.ptt_off_mute_ms;
    const JitterPackets jitter = jitter_packets(data_.common.jitter_ms, settings.packet_ms);
    settings.jitter_size = jitter.size;
    settings.jitter_start = jitter.start;
    return true;
}

bool SettingsBook::unwritten(size_t blob, std::span<uint8_t, kBlobMax> out, size_t &length) const {
    length = encode(data_, blob, out);
    const Blob &stored = stored_[blob];
    return length != stored.length || !std::equal(out.begin(), out.begin() + length, stored.bytes.begin());
}

// A longer blob than ours, of a later version, is not held: it differs from what we write anyway
void SettingsBook::written(size_t blob, std::span<const uint8_t> data) {
    Blob &stored = stored_[blob];
    stored.length = data.size() <= stored.bytes.size() ? data.size() : 0;
    std::copy_n(data.begin(), stored.length, stored.bytes.begin());
}

}  // namespace rrc
