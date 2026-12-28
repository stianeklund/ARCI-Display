// The keyboard of the radio unit editor: small and capital letters and the signs, one part for all of them, and three
// keys that repeat while they are held.
#pragma once

#include "settings/remote_edit.h"
#include "widgets/key.h"

namespace ui {

class RemoteKeyboard final : public Part {
public:
    enum class Press : uint8_t {
        Letter,
        Delete,
        Left,
        Right,
        Shift,  // Small or capital letters
        Signs,  // The signs, or back to the letters
    };
    using Action = Callback<Press, char>;  // The character comes with Press::Letter

    static int letter_count(KeyboardLayer layer);
    static char letter(KeyboardLayer layer, int index);
    static Rect letter_area(KeyboardLayer layer, int index);  // Where it is touched

    void create(lv_obj_t *parent, Action action);
    // The keys that the field does not take are dim
    void show(KeyboardLayer layer, RemoteField field);

private:
    void draw(Painter &painter) const override;
    static void on_touch(lv_event_t *event);
    template <Press kPress>
    static void on_key(void *keyboard) { static_cast<RemoteKeyboard *>(keyboard)->action_(kPress, 0); }
    static void on_shift(void *keyboard);

    Action action_;
    KeyboardLayer layer_ = KeyboardLayer::Lower;
    RemoteField field_ = RemoteField::Name;
    Key delete_, left_, right_, shift_, signs_;
};

}  // namespace ui
