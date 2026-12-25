// The F-key of a macro in the editor: the box that shows it, and the twelve places to choose from.
#pragma once

#include <array>

#include "settings/macro_cell.h"
#include "settings/macros_data.h"
#include "settings/text_lines.h"
#include "widgets/key.h"

namespace ui {

class MacroPlaceBox final : public Part {
public:
    void create(lv_obj_t *parent, const Rect &box, Action action);
    // loser: the macro that is on this F-key now, or null
    void show(int place, const MacroItem *loser, bool focused);

private:
    void draw(Painter &painter) const override;

    Rect box_ = {};
    int place_ = 0;
    TextLines replaces_;
    bool focused_ = false;
};

class MacroPlaces final : public Part {
public:
    void create(lv_obj_t *parent, Callback<int> choose);  // 0: no F-key
    void show(const MacrosData &data, const MacroDraft &draft, const MacroItem *loser);

private:
    void draw(Painter &painter) const override;
    static void on_none(void *places) { static_cast<MacroPlaces *>(places)->choose_(0); }

    Callback<int> choose_;
    std::array<MacroCell, kMacroPlaces> cells_;
    Key none_;
    char hint_[96] = {};  // What choosing this place does
    bool warning_ = false;
};

}  // namespace ui
