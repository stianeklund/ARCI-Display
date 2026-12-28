#include "settings/setting_rows.h"

#include <algorithm>

#include "remote_built.h"
#include "settings/layout.h"

namespace ui {

void SettingRows::open(lv_obj_t *parent, std::span<const RowSpec> specs, RowAction action) {
    close();  // First, so that two sections never need memory at the same time
    count_ = specs.size();
    rows_ = std::make_unique<SettingRow[]>(count_);
    // Of the client, the Remote page has seven rows, and the CW page eight, which share all the height there is
    const float height = kRemoteBuilt && count_ > 7   ? (kHeight - settings_layout::kRowsY) / static_cast<float>(count_)
                         : kRemoteBuilt && count_ > 6 ? 60.5f
                         : count_ > 5                 ? 70
                         : count_ > 4                 ? 84
                                                      : 96;
    for (size_t i = 0; i < count_; i++) {
        const float y = settings_layout::kRowsY + static_cast<float>(i) * height;
        rows_[i].create(parent, y, height, specs[i], static_cast<int>(i), action);
    }
}

void SettingRows::close() {
    rows_.reset();
    count_ = 0;
}

void SettingRows::show(std::span<const RowValue> values) {
    for (size_t i = 0; i < std::min(count_, values.size()); i++) rows_[i].show(values[i]);
}

}  // namespace ui
