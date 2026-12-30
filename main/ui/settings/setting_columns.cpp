#include "settings/setting_columns.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "settings/layout.h"
#include "widgets/knob_mark.h"

namespace ui {
namespace {

using namespace settings_layout;

constexpr TextSize kRowSize = TextSize::k18, kHeadingSize = TextSize::k16;
// From above the headings to the line over the editor
constexpr Rect kArea = {kContentX, kHeadingY - 8, kContentWidth, kEditorLineY + 2 - (kHeadingY - 8)};
constexpr size_t kValueBytes = 32;

// The room for a value beside the name of its row
float value_room(const RowSpec &spec) {
    return kColumnWidth - 2 * kTextInset - kLeastGap - text_width(spec.label, kRowSize, Weight::Wide);
}

}  // namespace

void SettingColumns::open(lv_obj_t *parent, const PageSpec &page, int row, RowAction change, Callback<int> chosen) {
    close();  // First, so that two pages never need memory at the same time
    parent_ = parent;
    page_ = page;
    change_ = change;
    on_chosen_ = chosen;
    count_ = static_cast<int>(std::min(page.rows.size(), kMostRows));
    chosen_ = row >= 0 && row < count_ ? row : 0;
    const int left = static_cast<int>(page_.left);
    pitch_ = row_pitch(std::max(left, count_ - left));
    create_part(parent, kArea);
    for (int i = 0; i < count_; i++) {
        Line &line = lines_[i];
        line.columns = this;
        line.row = i;
        line.value[0] = 0;
        line.off = line.alarm = false;
        const Rect area = area_of(i);
        // With the gap to the next one, so that a touch between two rows is not lost
        line.touch.create(obj(), {area.x, area.y - (pitch_ - area.h) / 2, area.w, pitch_});
        line.touch.set_action(Trigger::Press, {Line::on_press, &line});
    }
    create_editor();
}

void SettingColumns::close() {
    editor_.reset();
    if (obj() != nullptr) lv_obj_delete(obj());  // With the touch areas in it
    values_ = {};
    count_ = 0;
    chosen_ = 0;
    marked_ = false;
}

void SettingColumns::Line::on_press(void *context) {
    const Line &line = *static_cast<Line *>(context);
    line.columns->choose(line.row);
}

void SettingColumns::create_editor() {
    editor_.reset();
    editor_ = std::make_unique<SettingRow>();
    editor_->create(parent_, kEditorY, kEditorHeight, page_.rows[chosen_], chosen_, change_);
    editor_->show(values_[chosen_]);
}

void SettingColumns::choose(int row) {
    if (row != chosen_) {
        redraw_with_lines(chosen_);
        chosen_ = row;
        redraw_with_lines(chosen_);
        create_editor();
    }
    on_chosen_(chosen_);  // Also the same one again: the knob follows the finger
}

void SettingColumns::step(int clicks) { choose(wrapped(chosen_ + clicks, count_)); }

void SettingColumns::mark(bool here) {
    if (here == marked_) return;
    marked_ = here;
    const Rect area = area_of(chosen_);
    redraw({area.x, area.y, kKnobMarkWidth, area.h});
}

void SettingColumns::show(std::span<const RowValue> values) {
    for (int i = 0; i < std::min<int>(count_, static_cast<int>(values.size())); i++) {
        const RowSpec &spec = page_.rows[i];
        const RowValue &value = values[i];
        values_[i] = value;
        Line &line = lines_[i];
        char text[kValueBytes], shown[kValueBytes];
        value_text(spec, value, text, sizeof text);
        fit_text(text, value_room(spec), kRowSize, shown, sizeof shown, Weight::Wide);
        const bool off = value.dead || value.reason != Reason::None;
        const bool alarm = value.alarm && spec.type == RowType::Info;  // Other rows tell it in their note
        if (off == line.off && alarm == line.alarm && std::strcmp(shown, line.value) == 0) continue;
        std::memcpy(line.value, shown, sizeof shown);
        line.off = off;
        line.alarm = alarm;
        redraw(area_of(i));
    }
    if (count_ > 0) editor_->show(values_[chosen_]);
}

Rect SettingColumns::area_of(int row) const {
    const int left = static_cast<int>(page_.left);
    const int column = row < left ? 0 : 1, place = row < left ? row : row - left;
    return {kContentX + static_cast<float>(column) * (kColumnWidth + kColumnGap),
            kFirstRowY + static_cast<float>(place) * pitch_, kColumnWidth, row_height(pitch_)};
}

// The chosen row has no line above it and none below it
void SettingColumns::redraw_with_lines(int row) {
    const Rect area = area_of(row);
    const float beyond = pitch_ - area.h;
    redraw({area.x, area.y - beyond, area.w, area.h + 2 * beyond});
}

void SettingColumns::draw(Painter &painter) const {
    for (int column = 0; column < 2; column++) {
        const float x = kContentX + static_cast<float>(column) * (kColumnWidth + kColumnGap);
        painter.text(page_.headings[column], x + kLineInset, kHeadingY,
                     {.size = kHeadingSize, .color = color::kIdle, .weight = Weight::Medium});
    }
    for (int i = 0; i < count_; i++) draw_row(painter, i);
    painter.rect({kContentX, kEditorLineY, kContentWidth, kLineHeight}, color::kLine);
}

void SettingColumns::draw_row(Painter &painter, int row) const {
    const Rect area = area_of(row);
    const bool chosen = row == chosen_;
    const bool first = row == 0 || row == static_cast<int>(page_.left);
    if (chosen) painter.rect(area, color::kKey);
    if (chosen && marked_) painter.rect({area.x, area.y, kKnobMarkWidth, area.h}, color::kOn);
    if (!first && !chosen && row - 1 != chosen_) {
        painter.rect({area.x + kLineInset, area.y - 2, area.w - 2 * kLineInset, kLineHeight}, color::kLine);
    }
    const Line &line = lines_[row];
    const lv_color_t value_color = line.off                              ? color::kOff
                                   : line.alarm                          ? color::kTransmit
                                   : std::strcmp(line.value, "ON") == 0 ? color::kOn
                                                                         : color::kIdle;
    const float middle = area.y + area.h / 2;
    painter.text(page_.rows[row].label, area.x + kTextInset, middle,
                 {.size = kRowSize, .color = line.off ? color::kOff : color::kValue, .weight = Weight::Wide});
    painter.text(line.value, area.x + area.w - kTextInset, middle,
                 {.size = kRowSize, .color = value_color, .align = Align::Right, .weight = Weight::Wide});
}

}  // namespace ui
