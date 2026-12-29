#include "settings/setting_rows.h"

#include <algorithm>
#include <cstdlib>

#include "remote_built.h"
#include "settings/layout.h"

namespace ui {
namespace {

using namespace settings_layout;

constexpr float kMarkX = kMenuWidth + 6;

}  // namespace

void SettingRows::open(lv_obj_t *parent, std::span<const RowSpec> specs, RowAction action) {
    close();  // First, so that two sections never need memory at the same time
    parent_ = parent;
    count_ = specs.size();
    rows_ = std::make_unique<SettingRow[]>(count_);
    // Of the client, the Remote page has seven rows, and the CW page eight or nine, which share all the height there is
    const float height = kRemoteBuilt && count_ > 7   ? (kHeight - settings_layout::kRowsY) / static_cast<float>(count_)
                         : kRemoteBuilt && count_ > 6 ? 60.5f
                         : count_ > 5                 ? 70
                         : count_ > 4                 ? 84
                                                      : 96;
    for (size_t i = 0; i < count_; i++) {
        const float y = settings_layout::kRowsY + static_cast<float>(i) * height;
        rows_[i].create(parent, y, height, specs[i], static_cast<int>(i), action);
    }
    height_ = height;
}

void SettingRows::close() {
    mark_.reset();
    rows_.reset();
    count_ = 0;
    marked_ = kNoRow;
}

void SettingRows::mark(int row) {
    if (row == marked_) return;
    marked_ = row;
    if (row == kNoRow) {
        mark_->hide();
        return;
    }
    if (mark_ == nullptr) {
        mark_ = std::make_unique<KnobMark>();
        mark_->create(parent_, {kMarkX, kRowsY, kKnobMarkWidth, kHeight - kRowsY});
    }
    mark_->show({kMarkX, kRowsY + static_cast<float>(row) * height_ + 4, kKnobMarkWidth, height_ - 8});
}

int SettingRows::next(int clicks) const {
    const int count = static_cast<int>(count_), direction = clicks < 0 ? -1 : 1;
    int row = marked_;
    for (int click = 0; click < std::abs(clicks); click++) {
        for (int i = 0, to = row; i < count; i++) {
            to = wrapped(to + direction, count);
            if (!rows_[to].can_be_marked()) continue;
            row = to;
            break;
        }
    }
    return row;
}

void SettingRows::show(std::span<const RowValue> values) {
    for (size_t i = 0; i < std::min(count_, values.size()); i++) rows_[i].show(values[i]);
}

}  // namespace ui
