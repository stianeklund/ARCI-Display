// The rows of the open section. Only one section exists in memory.
#pragma once

#include "settings/setting_row.h"

namespace ui {

class SettingRows {
public:
    // Deletes the rows of the section that was open. The specs must stay in memory
    void open(lv_obj_t *parent, std::span<const RowSpec> specs, RowAction action);
    void close();
    void show(std::span<const RowValue> values);

private:
    std::unique_ptr<SettingRow[]> rows_;
    size_t count_ = 0;
};

}  // namespace ui
