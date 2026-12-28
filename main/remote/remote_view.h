// What Settings > Remote shows and does with its touches. Only in a build with the client. LVGL task only.
#pragma once

#include "settings/section_remote.h"
#include "settings/settings_screen.h"

// Read now. It stays in memory, because the rows point into it
const ui::RemoteData &remote_now();

// A touch on the page. The caller shows the page again
void remote_row_touched(ui::SettingsScreen &screen, ui::RemoteRow row, int value);
// SAVE in the editor. It closes when the profile is stored, and says so when it is not
void remote_save(ui::SettingsScreen &screen, const ui::RemoteDraft &draft);
