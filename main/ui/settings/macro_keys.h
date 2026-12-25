// What F1 to F6 do when they are pressed and held.
#pragma once

#include <array>

#include "settings/macro_cell.h"
#include "settings/macros_data.h"

namespace ui {

class MacroKeys final : public Part {
public:
    void create(lv_obj_t *screen, Callback<int> choose);  // The place, 1 to 12
    void show(const MacrosData &data);

private:
    void draw(Painter &painter) const override;

    std::array<MacroCell, kMacroPlaces> cells_;
};

}  // namespace ui
