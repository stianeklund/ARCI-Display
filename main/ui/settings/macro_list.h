// The macros in two columns, with page keys when they do not fit. Also used to choose one for an F-key.
#pragma once

#include <memory>

#include "settings/macro_cell.h"
#include "settings/macros_data.h"
#include "widgets/key.h"

namespace ui {

class MacroList final : public Part {
public:
    enum class Press : uint8_t { Macro, Page, NoMacro, Edit, Refused };
    using Action = Callback<Press, int>;  // With the number of the macro, or of the page

    void create(lv_obj_t *screen, bool choosing, Action action);

    // selected: the macro that is in use, or 0. page 0 is the page with that one
    void show(const MacrosData &data, uint8_t selected, int page);

private:
    struct Layout {
        int rows = 0;  // In each column
        float pitch = 0;
        bool operator==(const Layout &) const = default;
    };

    void draw(Painter &painter) const override;
    Layout layout_for(int count) const;
    void create_cells();
    void show_pages(int page, int pages);
    static void on_cell(void *list, int index);
    template <int kDirection>
    static void on_page(void *context) {
        const MacroList &list = *static_cast<MacroList *>(context);
        list.action_(Press::Page, list.page_ + kDirection);
    }
    static void on_no_macro(void *list);
    static void on_edit(void *list);

    bool choosing_ = false, link_ = false;
    Action action_;
    Layout layout_;
    std::unique_ptr<MacroCell[]> cells_;
    std::unique_ptr<uint8_t[]> shown_;  // The number of the macro in each cell
    uint8_t selected_ = 0;
    int page_ = 1, pages_ = 1;
    const char *message_ = "";  // Instead of the macros
    Key no_macro_, edit_, back_, forward_;
};

}  // namespace ui
