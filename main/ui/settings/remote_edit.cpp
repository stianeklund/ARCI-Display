#include "settings/remote_edit.h"

#include <algorithm>
#include <cstring>

#include "theme/typography.h"

namespace ui {
namespace {

struct FieldText {
    char *text;
    size_t most;  // Bytes without the end
};

FieldText field_of(RemoteDraft &draft) {
    switch (draft.field) {
        case RemoteField::Name: return {draft.profile.name, kRemoteNameMax};
        case RemoteField::Address: return {draft.profile.host, kRemoteHostMax};
        case RemoteField::User: return {draft.profile.user, kRemoteUserMax};
        case RemoteField::Password: break;
    }
    return {draft.password, kRemotePasswordMax};
}

int length_of(RemoteDraft &draft) { return static_cast<int>(std::strlen(field_of(draft).text)); }

}  // namespace

RemoteDraft draft_of(int index, const RemoteProfile &profile) {
    RemoteDraft draft = {.index = index, .profile = profile};
    use_field(draft, RemoteField::Address, static_cast<int>(kRemoteHostMax));
    return draft;
}

bool allowed_in(RemoteField field, char letter) {
    if (letter < ' ' || letter > '~') return false;
    if (field == RemoteField::Address) return letter != ' ';
    if (field == RemoteField::User) return letter != '"';
    return true;
}

void use_field(RemoteDraft &draft, RemoteField field, int caret) {
    draft.field = field;
    const int length = length_of(draft);
    draft.caret = field == RemoteField::Password ? length : std::clamp(caret, 0, length);
}

void type_letter(RemoteDraft &draft, char letter) {
    const FieldText field = field_of(draft);
    const size_t length = std::strlen(field.text);
    if (length >= field.most || !allowed_in(draft.field, letter)) return;
    const size_t at = std::min<size_t>(draft.caret, length);
    std::memmove(field.text + at + 1, field.text + at, length - at + 1);
    field.text[at] = letter;
    draft.caret = static_cast<int>(at) + 1;
    if (draft.layer == KeyboardLayer::Upper) draft.layer = KeyboardLayer::Lower;
}

void erase_letter(RemoteDraft &draft) {
    char *text = field_of(draft).text;
    const int before = index_before(text, draft.caret);
    std::memmove(text + before, text + draft.caret, std::strlen(text + draft.caret) + 1);
    draft.caret = before;
}

void move_caret(RemoteDraft &draft, int direction) {
    const char *text = field_of(draft).text;
    draft.caret = direction < 0 ? index_before(text, draft.caret) : index_after(text, draft.caret);
}

const char *shown_password(const RemoteDraft &draft) {
    if (draft.field == RemoteField::Password) return draft.password;
    return draft.password[0] != 0 || draft.profile.password_set ? "********" : "";
}

const char *password_note(const RemoteDraft &draft) {
    if (draft.field != RemoteField::Password) return "";
    return draft.password[0] == 0 && draft.profile.password_set ? "Empty: the old one stays" : "Up to 10 characters";
}

}  // namespace ui
