// The body of a settings page: two columns of names with values, and below them the editor of the chosen one.
// The amber bar of the SHIFT/WIDTH knob of ARCI stands in the chosen row.
#pragma once

#include <array>
#include <memory>
#include <span>

#include "settings/setting_row.h"

namespace ui {

class SettingColumns final : public Part {
public:
    static constexpr size_t kMostRows = 12;  // Seven, and five beside them

    // Deletes what was open. The page and its texts must stay in memory. A row that the page does not have counts as
    // the first one. chosen is told each row that gets the editor
    void open(lv_obj_t *parent, const PageSpec &page, int row, RowAction change, Callback<int> chosen);
    void close();
    // Equal values draw nothing
    void show(std::span<const RowValue> values);

    // Counted through both columns
    int chosen() const { return chosen_; }
    bool is_open() const { return count_ > 0; }

    // The knob is in the page: the bar is at the chosen row
    bool marked() const { return marked_; }
    void mark(bool here);
    void step(int clicks);  // Chooses another row, round at the ends
    bool touch_only() const { return page_.rows[chosen_].touch_only; }
    Reason turn(int clicks, int speed) { return editor_->turn(clicks, speed); }  // The chosen setting
    void push() { editor_->push(); }

private:
    struct Line {
        static void on_press(void *line);

        SettingColumns *columns = nullptr;
        int row = 0;
        TouchArea touch;
        // As it is drawn now
        char value[32] = {};
        bool off = false;
        bool alarm = false;
    };

    void choose(int row);
    void create_editor();
    Rect area_of(int row) const;
    void redraw_with_lines(int row);
    void draw(Painter &painter) const override;
    void draw_row(Painter &painter, int row) const;

    lv_obj_t *parent_ = nullptr;
    PageSpec page_;
    RowAction change_;
    Callback<int> on_chosen_;
    float pitch_ = 0;  // Of the rows of the open page
    int count_ = 0;
    int chosen_ = 0;
    bool marked_ = false;
    std::array<RowValue, kMostRows> values_ = {};
    std::array<Line, kMostRows> lines_;
    std::unique_ptr<SettingRow> editor_;
};

}  // namespace ui
