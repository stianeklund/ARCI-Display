// What is typed into the editor of a radio unit: its limits, its characters, and the password, which can only be
// replaced, never read.
#pragma once

#include "settings/remote_data.h"

namespace ui {

enum class RemoteField : uint8_t { Name, Address, User, Password };
enum class KeyboardLayer : uint8_t { Lower, Upper, Symbols };

struct RemoteDraft {
    int index = 0;  // Of the profile
    RemoteProfile profile;
    char password[kRemotePasswordMax + 1] = {};  // Empty: the stored one stays
    RemoteField field = RemoteField::Address;    // The one in use
    KeyboardLayer layer = KeyboardLayer::Lower;
    int caret = 0;  // Bytes before it

    // For the client: nullptr leaves the stored password as it is
    const char *new_password() const { return password[0] != 0 ? password : nullptr; }
};

// The draft of a stored profile, with the address in use
RemoteDraft draft_of(int index, const RemoteProfile &profile);

// An address has no spaces, a user name no quotation mark
bool allowed_in(RemoteField field, char letter);

// In a password the caret goes to the end
void use_field(RemoteDraft &draft, RemoteField field, int caret);
// Nothing when it is not allowed or the field is full. SHIFT is for one character
void type_letter(RemoteDraft &draft, char letter);
void erase_letter(RemoteDraft &draft);
void move_caret(RemoteDraft &draft, int direction);  // -1 or 1

// The password as it is shown: readable only while it is typed
const char *shown_password(const RemoteDraft &draft);
const char *password_note(const RemoteDraft &draft);

}  // namespace ui
