// Settings > Remote: the connection to a radio unit. Only a build with the client has this page
#pragma once

#include <array>

#include "settings/remote_data.h"
#include "settings/setting_row.h"

namespace ui {

enum class RemoteRow : uint8_t { Connection, Profile, RadioUnit, ConnectAtStart, MicGain, JitterBuffer, TxTimeLimit };

// What the connection row says of the status. The text is a constant
struct ConnectionNote {
    const char *text = "";
    bool alarm = false;  // An error: red
};
ConnectionNote connection_note(const RemoteStatus &status, bool has_host);

std::span<const RowSpec> remote_specs();
// The rows point into data, which must stay as long as they are shown
std::array<RowValue, 7> remote_rows(const RemoteData &data);

}  // namespace ui
