#include "settings/remote_editor.h"

namespace ui {
namespace {

constexpr float kMargin = 16, kGap = 8;
constexpr float kSaveX = kWidth - kMargin - 128, kCancelX = kSaveX - 120;
constexpr float kTitleRight = 520;
constexpr float kNameWidth = 250;
constexpr float kHalf = (kWidth - 2 * kMargin - kGap) / 2;
constexpr Rect kNameBox = {kMargin, 64, kNameWidth, TextField::kHeight};
constexpr Rect kAddressBox = {kMargin + kNameWidth + kGap, 64, kWidth - 2 * kMargin - kNameWidth - kGap,
                              TextField::kHeight};
constexpr Rect kUserBox = {kMargin, 132, kHalf, TextField::kHeight};
constexpr Rect kPasswordBox = {kMargin + kHalf + kGap, 132, kHalf, TextField::kHeight};

}  // namespace

void RemoteEditor::create(lv_obj_t *screen, const RemoteDraft &draft, Callback<Press> action) {
    draft_ = draft;
    action_ = action;
    create_cover(screen, "Radio unit", kTitleRight);
    create_head_key(cancel_, kCancelX, 112, "CANCEL", {on_key<Press::Cancel>, this});
    create_head_key(save_, kSaveX, 128, "SAVE", {on_key<Press::Save>, this});
    save_.set_look(KeyLook::Selected);
    name_.create(obj(), kNameBox, "NAME", {on_field<RemoteField::Name>, this});
    address_.create(obj(), kAddressBox, "ADDRESS", {on_field<RemoteField::Address>, this});
    user_.create(obj(), kUserBox, "USER", {on_field<RemoteField::User>, this});
    password_.create(obj(), kPasswordBox, "PASSWORD", {on_field<RemoteField::Password>, this});
    keyboard_.create(obj(), {on_keyboard, this});
    refresh();
}

void RemoteEditor::refresh() {
    const auto caret = [this](RemoteField field) { return draft_.field == field ? draft_.caret : -1; };
    name_.show({.text = draft_.profile.name, .caret = caret(RemoteField::Name)});
    address_.show({.text = draft_.profile.host, .caret = caret(RemoteField::Address)});
    user_.show({.text = draft_.profile.user, .caret = caret(RemoteField::User)});
    password_.show({.text = shown_password(draft_), .caret = caret(RemoteField::Password), .note = password_note(draft_)});
    keyboard_.show(draft_.layer, draft_.field);
}

void RemoteEditor::use(RemoteField field, int caret) {
    use_field(draft_, field, caret);
    refresh();
}

void RemoteEditor::on_keyboard(void *context, RemoteKeyboard::Press press, char letter) {
    RemoteEditor &editor = *static_cast<RemoteEditor *>(context);
    RemoteDraft &draft = editor.draft_;
    switch (press) {
        case RemoteKeyboard::Press::Letter: type_letter(draft, letter); break;
        case RemoteKeyboard::Press::Delete: erase_letter(draft); break;
        case RemoteKeyboard::Press::Left: move_caret(draft, -1); break;
        case RemoteKeyboard::Press::Right: move_caret(draft, 1); break;
        case RemoteKeyboard::Press::Shift:
            draft.layer = draft.layer == KeyboardLayer::Upper ? KeyboardLayer::Lower : KeyboardLayer::Upper;
            break;
        case RemoteKeyboard::Press::Signs:
            draft.layer = draft.layer == KeyboardLayer::Symbols ? KeyboardLayer::Lower : KeyboardLayer::Symbols;
            break;
    }
    editor.refresh();
}

}  // namespace ui
