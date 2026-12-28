#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "settings_model.h"

// The stored form of the settings. A blob is a version byte followed by items of tag, length and value, numbers little
// endian. So data of an older or newer version still gives every item both know.
namespace rrc {

inline constexpr uint8_t kSettingsVersion = 1;
inline constexpr size_t kBlobMax = 160;

// Returns the bytes used, 0 if `out` is too small
size_t encode_common(const CommonSettings &settings, std::span<uint8_t> out);
size_t encode_profile(const StoredProfile &profile, std::span<uint8_t> out);

// An item that is missing, cut off or has a value that is not taken leaves what `settings` holds, which the caller sets
// to the default first. Never fails.
void decode_common(std::span<const uint8_t> blob, CommonSettings &settings);
void decode_profile(std::span<const uint8_t> blob, StoredProfile &profile);

}  // namespace rrc
