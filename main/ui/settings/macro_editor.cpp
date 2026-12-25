#include "settings/macro_editor.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace ui {
namespace {

constexpr float kMargin = 16;
constexpr float kSaveX = kWidth - kMargin - 128, kCancelX = kSaveX - 120, kDeleteX = kCancelX - 136;
constexpr float kPlaceX = kMargin + floor_px((kWidth - 2 * kMargin) * 0.6f + 0.5f);
constexpr Rect kNameBox = {kMargin, 64, kPlaceX - kMargin - 8, TextField::kHeight};
constexpr Rect kCommandBox = {kMargin, 132, kWidth - 2 * kMargin, TextField::kHeight};
constexpr Rect kPlaceBox = {kPlaceX, 64, kWidth - kMargin - kPlaceX, TextField::kHeight};

void create_key(Key &key, lv_obj_t *parent, float x, float width, const char *text, Action action) {
    key.create(parent, {x, 4, width, 48}, {x, 0, width, 56});
    key.set_text(text);
    key.set_action(Trigger::Press, action);
}

}  // namespace

void MacroEditor::create(lv_obj_t *screen, const MacroDraft &draft, Callback<Press> action) {
    draft_ = draft;
    if (!is_new()) before_ = draft;
    action_ = action;
    char title[32] = "New macro";
    if (!is_new()) std::snprintf(title, sizeof title, "Edit macro #%d", draft.id);
    create_cover(screen, title, (is_new() ? kCancelX : kDeleteX) - 16);
    if (!is_new()) create_key(delete_, obj(), kDeleteX, 104, "DELETE", {on_key<Press::Delete>, this});
    create_key(cancel_, obj(), kCancelX, 112, "CANCEL", {on_key<Press::Cancel>, this});
    create_key(save_, obj(), kSaveX, 128, "SAVE", {on_key<Press::Save>, this});
    name_.create(obj(), kNameBox, "NAME", {on_field<MacroField::Name>, this});
    command_.create(obj(), kCommandBox, "CAT COMMANDS", {on_field<MacroField::Command>, this});
    place_.create(obj(), kPlaceBox, {on_place_box, this});
    caret_ = static_cast<int>(sizeof draft.command);  // At the end
}

void MacroEditor::show(const MacrosData &data) {
    data_ = &data;
    refresh();
}

void MacroEditor::refresh() {
    const MacroItem *there = data_->on_place(draft_.place);
    const MacroItem *loser = there != nullptr && there->id != draft_.id ? there : nullptr;
    const Missing missing = missing_in(draft_, before_);
    const bool complete = missing.text[0] == 0, link = data_->link;

    if (!is_new()) delete_.set_look(link ? KeyLook::Danger : KeyLook::Dim);
    save_.set_look(!link ? KeyLook::Dim : complete ? KeyLook::Selected : KeyLook::Waiting);

    const MacroField field = draft_.field;
    const size_t used = texts_length(draft_.name, draft_.command);
    const auto note = [&](MacroField of, bool full, char *out, size_t size) {
        const bool lacks = !complete && missing.field == of;
        full = full && field == of && used <= kMacroTextsMax;
        std::snprintf(out, size, "%s%s%s", full ? "Full" : "", full && lacks ? ". " : "", lacks ? missing.text : "");
    };
    char text[32];
    note(MacroField::Name, used >= kMacroTextsMax || std::strlen(draft_.name) >= kMacroNameMax, text, sizeof text);
    name_.show({.text = draft_.name, .caret = field == MacroField::Name ? caret_ : -1, .note = text});
    note(MacroField::Command, used >= kMacroTextsMax, text, sizeof text);
    command_.show({.text = draft_.command,
                   .caret = field == MacroField::Command ? caret_ : -1,
                   .transmits = transmits(draft_.command),
                   .note = text});
    place_.show(draft_.place, loser, field == MacroField::Place);

    if (field == MacroField::Place) {
        keyboard_.reset();
        if (places_ == nullptr) {
            places_ = std::make_unique<MacroPlaces>();
            places_->create(obj(), {on_place, this});
        }
        places_->show(*data_, draft_, loser);
    } else {
        places_.reset();
        if (keyboard_ == nullptr) {
            keyboard_ = std::make_unique<MacroKeyboard>();
            keyboard_->create(obj(), {on_keyboard, this});
        }
        keyboard_->show_semicolon(field == MacroField::Command);
    }
}

void MacroEditor::use(MacroField field, int caret) {
    draft_.field = field;
    caret_ = caret;
    refresh();
}

void MacroEditor::type(char letter) {
    const bool name = draft_.field == MacroField::Name;
    char *text = name ? draft_.name : draft_.command;
    const size_t length = std::strlen(text), most = name ? kMacroNameMax : kMacroTypedMax;
    if (length >= most) return;
    const size_t at = std::min<size_t>(caret_, length);
    std::memmove(text + at + 1, text + at, length - at + 1);
    text[at] = letter;
    if (texts_length(draft_.name, draft_.command) > kMacroTextsMax) {  // Not possible: back as it was
        std::memmove(text + at, text + at + 1, length - at + 1);
        return;
    }
    caret_ = static_cast<int>(at) + 1;
}

void MacroEditor::erase() {
    char *text = draft_.field == MacroField::Name ? draft_.name : draft_.command;
    const int before = index_before(text, caret_);
    std::memmove(text + before, text + caret_, std::strlen(text + caret_) + 1);
    caret_ = before;
}

void MacroEditor::on_keyboard(void *context, MacroKeyboard::Press press, char letter) {
    MacroEditor &editor = *static_cast<MacroEditor *>(context);
    const char *text = editor.draft_.field == MacroField::Name ? editor.draft_.name : editor.draft_.command;
    const int length = static_cast<int>(std::strlen(text));
    editor.caret_ = std::min(editor.caret_, length);
    switch (press) {
        case MacroKeyboard::Press::Letter: editor.type(letter); break;
        case MacroKeyboard::Press::Delete: editor.erase(); break;
        case MacroKeyboard::Press::Left: editor.caret_ = index_before(text, editor.caret_); break;
        case MacroKeyboard::Press::Right: editor.caret_ = index_after(text, editor.caret_); break;
    }
    editor.refresh();
}

void MacroEditor::on_place(void *context, int place) {
    MacroEditor &editor = *static_cast<MacroEditor *>(context);
    editor.draft_.place = static_cast<uint8_t>(place);
    editor.refresh();
}

void MacroEditor::press(Press press) {
    if (press == Press::Save) {
        const Missing missing = missing_in(draft_, before_);
        if (missing.text[0] != 0) {
            use(missing.field, static_cast<int>(sizeof draft_.command));
            return;
        }
    }
    action_(press != Press::Cancel && !data_->link ? Press::Refused : press);
}

}  // namespace ui
