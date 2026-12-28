#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "client_settings.h"
#include "rrc_client_status.h"
#include "settings_codec.h"

namespace rrc {

enum class SettingsResult : uint8_t { kOk, kInvalid, kInUse };

// The settings and their rules, without the flash. One owner; the caller locks.
//
// A profile is neither selected nor edited while the connection is wanted or up, so that PTT can never end up at
// another radio. A connect request counts from connect_requested(), before anything else knows of it.
class SettingsBook {
public:
    // The common settings and the five profiles, each a blob of its own
    static constexpr size_t kBlobs = 1 + kProfiles;

    explicit SettingsBook(const SettingsData &defaults);

    // What the flash holds of a blob, at the start
    void load(size_t blob, std::span<const uint8_t> data);

    const SettingsData &data() const { return data_; }
    Profile read_profile(size_t index) const;  // index < kProfiles
    bool profile_set() const;                  // The selected one has a host

    SettingsResult set(Setting setting, int value);
    SettingsResult write_profile(size_t index, const ProfileUpdate &update, ClientState state);
    SettingsResult select_profile(size_t index, ClientState state);

    // From the request to connect until the engine has acted on it
    void connect_requested() { ++connects_; }
    void connect_done() { connects_ -= connects_ > 0 ? 1 : 0; }

    // Puts the selected profile and what a call takes from the common settings into `settings`. False if the profile
    // is empty.
    bool fill(ClientSettings &settings) const;

    // True if the flash does not hold what is in blob `blob`: `out` then does, `length` bytes of it
    bool unwritten(size_t blob, std::span<uint8_t, kBlobMax> out, size_t &length) const;
    void written(size_t blob, std::span<const uint8_t> data);

private:
    bool in_use(ClientState state) const { return connects_ > 0 || state != ClientState::kIdle; }
    size_t encode(const SettingsData &data, size_t blob, std::span<uint8_t> out) const;

    struct Blob {
        std::array<uint8_t, kBlobMax> bytes{};
        size_t length = 0;
    };

    SettingsData data_;
    std::array<Blob, kBlobs> stored_{};  // What the flash holds, or what it would hold for the defaults
    uint32_t connects_ = 0;
};

}  // namespace rrc
