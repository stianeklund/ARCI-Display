#include "remote/remote_view.h"

#include "remote/remote_client.h"

namespace {
using ui::RemoteData;
using ui::RemoteRow;
using ui::RemoteSetting;

RemoteData &data() {
    static RemoteData data;
    return data;
}

void touch_connection(ui::SettingsScreen &screen, bool on) {
    const RemoteData &now = remote_now();
    if (on && now.profiles[now.selected].host[0] == 0) screen.show_toast("NO ADDRESS");
    else if (!remote_connect(on)) screen.show_toast("NOT POSSIBLE");
}

void edit_profile(ui::SettingsScreen &screen) {
    const RemoteData &now = remote_now();
    if (now.status.wanted()) screen.show_refusal(ui::Reason::ConnectionOn);
    else screen.edit_remote(ui::draft_of(now.selected, now.profiles[now.selected]));
}
}  // namespace

const RemoteData &remote_now() {
    remote_read(data());
    return data();
}

void remote_row_touched(ui::SettingsScreen &screen, RemoteRow row, int value) {
    switch (row) {
        case RemoteRow::Connection: touch_connection(screen, value != 0); break;
        case RemoteRow::Profile:
            if (!remote_select_profile(value)) screen.show_refusal(ui::Reason::ConnectionOn);
            break;
        case RemoteRow::RadioUnit: edit_profile(screen); break;
        case RemoteRow::ConnectAtStart: remote_set(RemoteSetting::ConnectAtStart, value); break;
        case RemoteRow::JitterBuffer: remote_set(RemoteSetting::JitterMs, value); break;
        case RemoteRow::KeyDelay: remote_set(RemoteSetting::KeyDelayMs, value); break;
        case RemoteRow::TxTimeLimit: remote_set(RemoteSetting::TxLimitS, value); break;
    }
}

void remote_save(ui::SettingsScreen &screen, const ui::RemoteDraft &draft) {
    if (!remote_save_profile(draft.index, draft.profile, draft.new_password())) {
        screen.show_toast("NOT SAVED");
        return;
    }
    screen.open(ui::Section::Remote);  // Closes the editor, and the rows take the new texts
}
