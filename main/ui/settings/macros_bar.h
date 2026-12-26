// The keys along the top of the macros page: which list is shown, or for which F-key a macro is chosen. NEW, and REFRESH
// beside the lists.
#pragma once

#include "settings/macros_data.h"
#include "widgets/key.h"

namespace ui {

enum class MacrosView : uint8_t { Keys, All, Choose };

class MacrosBar final : public Part {
public:
    enum class Press : uint8_t { New, Refresh, Keys, All, Cancel, Refused };

    // place: the F-key to choose for, only with MacrosView::Choose. The other two views can be changed with show()
    void create(lv_obj_t *screen, MacrosView view, int place, Callback<Press> action);
    void show(MacrosView view, const MacrosData &data);

private:
    void draw(Painter &painter) const override;
    template <Press kPress>
    static void on_key(void *bar) { static_cast<MacrosBar *>(bar)->action_(kPress); }
    template <Press kPress>
    static void on_change(void *bar);

    MacrosView view_ = MacrosView::Keys;
    int place_ = 0;
    char count_[12] = {};  // How many there are, or have no F-key
    bool link_ = false;
    Callback<Press> action_;
    Key new_, refresh_, keys_, all_, cancel_;
};

}  // namespace ui
