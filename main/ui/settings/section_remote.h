// Settings > Remote: the connection to a radio unit. Only a build with the client has this page
#pragma once

#include <array>

#include "settings/remote_data.h"
#include "settings/setting_row.h"

namespace ui {

// Left column: the connection. From JitterBuffer the right one: the times
enum class RemoteRow : uint8_t { Connection, Profile, RadioUnit, ConnectAtStart, JitterBuffer, KeyDelay, TxTimeLimit };

// What the connection row says of the status. The text is a constant, or with a loss in it one that the next such note
// writes over, which then has another version
struct ConnectionNote {
    const char *text = "";
    bool alarm = false;  // An error: red
    uint32_t version = 0;
};
// audio_loss: see RemoteData. Said only of a call in which all is well
ConnectionNote connection_note(const RemoteStatus &status, bool has_host, std::optional<uint16_t> audio_loss = {});

PageSpec remote_page();
// The rows point into data, which must stay as long as they are shown
std::array<RowValue, 7> remote_rows(const RemoteData &data);

}  // namespace ui
