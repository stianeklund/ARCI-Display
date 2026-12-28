// Name, address, user and password of one radio unit, with a keyboard in the lower half of the screen.
#pragma once

#include "settings/cover_page.h"
#include "settings/remote_edit.h"
#include "settings/remote_keyboard.h"
#include "settings/text_field.h"

namespace ui {

class RemoteEditor final : public CoverPage {
public:
    enum class Press : uint8_t { Save, Cancel };

    void create(lv_obj_t *screen, const RemoteDraft &draft, Callback<Press> action);
    const RemoteDraft &draft() const { return draft_; }

private:
    void refresh();
    template <Press kPress>
    static void on_key(void *editor) { static_cast<RemoteEditor *>(editor)->action_(kPress); }
    template <RemoteField kField>
    static void on_field(void *editor, int caret) { static_cast<RemoteEditor *>(editor)->use(kField, caret); }
    void use(RemoteField field, int caret);
    static void on_keyboard(void *editor, RemoteKeyboard::Press press, char letter);

    RemoteDraft draft_;
    Callback<Press> action_;
    Key cancel_, save_;
    TextField name_, address_, user_, password_;
    RemoteKeyboard keyboard_;
};

}  // namespace ui
