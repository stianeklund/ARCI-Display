// The rows of the open section. Only one section exists in memory.
#pragma once

#include "settings/knob_mark.h"
#include "settings/setting_row.h"

namespace ui {

class SettingRows {
public:
    // Deletes the rows of the section that was open. The specs must stay in memory
    void open(lv_obj_t *parent, std::span<const RowSpec> specs, RowAction action);
    void close();
    void show(std::span<const RowValue> values);

    // Where the knob is
    static constexpr int kNoRow = -1;
    int marked() const { return marked_; }
    void mark(int row);           // Or kNoRow
    int next(int clicks) const;   // From the marked row, only over rows that can be changed. Without one: the first
    Reason turn(int clicks, int speed) { return rows_[marked_].turn(clicks, speed); }  // The marked row
    void push() { rows_[marked_].push(); }

private:
    lv_obj_t *parent_ = nullptr;
    std::unique_ptr<SettingRow[]> rows_;
    std::unique_ptr<KnobMark> mark_;  // Only exists when the knob is used
    size_t count_ = 0;
    float height_ = 0;  // Of a row
    int marked_ = kNoRow;
};

}  // namespace ui
