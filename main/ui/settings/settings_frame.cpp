#include "settings/settings_frame.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "settings/layout.h"

namespace ui {
namespace {

using namespace settings_layout;

struct SectionInfo {
    const char *name;
    Symbol symbol;
    lv_color_t symbol_color;
    bool line_above = false;
};

// In the order of Section
constexpr SectionInfo kSections[kSectionCount] = {
    {"Main screen", Symbol::MainScreen, color::kValue},
    {"Meters", Symbol::Meters, color::kMeasure},
    {"Display", Symbol::Display, color::kMeasure},
    {"Antennas", Symbol::Antennas, color::kFilter, true},
    {"CW", Symbol::Cw, color::kReceive},
    {"Audio levels", Symbol::Audio, color::kReceive},
    {"Macros", Symbol::Macros, color::kOn, true},
    {"CAT & transverter", Symbol::Cat, color::kReceive},
};

constexpr const SectionInfo &info(Section section) { return kSections[static_cast<size_t>(section)]; }

constexpr float kItemHeight = (kHeight - kHeaderHeight) / kSectionCount;
constexpr float item_y(Section section) { return kHeaderHeight + static_cast<float>(section) * kItemHeight; }

constexpr float kSymbolX = 28, kNameX = 48;  // The centre of the symbol, the start of the name
constexpr Rect kMark = {16, 13, 50, 30};
constexpr Rect kMenuHead = {0, 0, kMenuWidth, kHeaderHeight};
constexpr Rect kCloseKey = {kMenuWidth - 108, 6, 100, 44};
constexpr Rect kCloseTouch = {kMenuWidth - 116, 0, 116, kHeaderHeight - 2};
constexpr Rect kHeader = {kContentX, 0, kContentWidth, 50};
constexpr float kRight = kContentX + kContentWidth;
constexpr float kMessageGap = 20;

constexpr Weight message_weight(MessageKind kind) { return kind == MessageKind::Toast ? Weight::Wide : Weight::Medium; }

constexpr lv_color_t message_color(MessageKind kind) {
    switch (kind) {
        case MessageKind::Note: return color::kIdle;
        case MessageKind::Warning: return color::kTransmit;
        case MessageKind::Toast: return color::kOn;
    }
    return color::kIdle;
}

}  // namespace

void draw_state_mark(Painter &painter, StateMark mark) {
    if (mark == StateMark::None) return;
    const bool lost = mark == StateMark::LinkLost;
    painter.rect(kMark, color::kTransmit);
    painter.text(lost ? "LOST" : "TX", kMark.x + kMark.w / 2, kMark.y + kMark.h / 2,
                 {.size = lost ? TextSize::k16 : TextSize::k20, .align = Align::Center});
}

Message message_for(std::span<const RowValue> rows) {
    for (const RowValue &row : rows) {
        switch (row.reason) {
            case Reason::None: break;
            case Reason::Locked: return {"Locked: dim keys cannot be changed", MessageKind::Note};
            case Reason::OnAir: return {"On air: dim keys cannot be changed", MessageKind::Warning};
            case Reason::TransmitUnknown: return {"TX unknown: dim keys cannot be changed", MessageKind::Warning};
            case Reason::LinkLost: return {"Link lost: dim keys cannot be changed", MessageKind::Warning};
            case Reason::RadioOff: return {"Radio off: dim keys cannot be changed", MessageKind::Note};
        }
    }
    return {};
}

void SettingsFrame::create(lv_obj_t *screen, Callback<Section> open, Action close) {
    open_ = open;
    menu_head_.create(screen);
    close_.create(screen, kCloseKey, kCloseTouch);
    close_.set_text("CLOSE");
    close_.set_action(Trigger::Press, close);
    for (size_t i = 0; i < items_.size(); i++) items_[i].create(screen, static_cast<Section>(i), open_);
    header_.create(screen);
}

void SettingsFrame::show_section(Section section) {
    for (size_t i = 0; i < items_.size(); i++) items_[i].show(static_cast<Section>(i) == section);
    header_.show(section);
}

void SettingsFrame::MenuHead::create(lv_obj_t *screen) { create_part(screen, kMenuHead); }

void SettingsFrame::MenuHead::show(StateMark mark) {
    if (mark == mark_) return;
    mark_ = mark;
    redraw({kMark.x, kMark.y, kCloseKey.x - kMark.x, kMark.h});
}

void SettingsFrame::MenuHead::draw(Painter &painter) const {
    painter.rect(kMenuHead, color::kPanel);
    if (mark_ == StateMark::None) {
        painter.text("Settings", kMark.x, kTitleY, {.size = TextSize::k20, .weight = Weight::Wide});
        return;
    }
    draw_state_mark(painter, mark_);
}

void SettingsFrame::MenuItem::create(lv_obj_t *screen, Section section, const Callback<Section> &open) {
    section_ = section;
    action_ = &open;
    create_part(screen, {0, item_y(section), kMenuWidth, kItemHeight});
    set_action(Trigger::Press, {on_press, this});
}

void SettingsFrame::MenuItem::on_press(void *context) {
    const MenuItem &item = *static_cast<MenuItem *>(context);
    (*item.action_)(item.section_);
}

void SettingsFrame::MenuItem::show(bool open) {
    if (open == open_) return;
    open_ = open;
    redraw();
}

void SettingsFrame::MenuItem::draw(Painter &painter) const {
    const float y = item_y(section_);
    painter.rect({0, y, kMenuWidth, kItemHeight}, open_ ? color::kKey : color::kPanel);
    if (open_) painter.rect({0, y, 5, kItemHeight}, color::kOn);
    // A line above an item covers the last pixel of the item before it, so both draw their share of it
    const size_t next = static_cast<size_t>(section_) + 1;
    if (info(section_).line_above) painter.rect({16, y - 1, kMenuWidth - 32, kLineHeight}, color::kLine);
    if (next < kSectionCount && kSections[next].line_above) {
        painter.rect({16, y + kItemHeight - 1, kMenuWidth - 32, kLineHeight}, color::kLine);
    }
    painter.symbol(info(section_).symbol, kSymbolX, y + kItemHeight / 2, SymbolSize::k24, info(section_).symbol_color);
    painter.text(info(section_).name, kNameX, y + kItemHeight / 2,
                 {.size = TextSize::k18, .color = open_ ? color::kValue : color::kIdle, .weight = Weight::Wide});
}

void SettingsFrame::Header::create(lv_obj_t *screen) { create_part(screen, kHeader); }

void SettingsFrame::Header::show(Section section) {
    if (section == section_) return;
    section_ = section;
    lay_out_message();
    redraw();
}

void SettingsFrame::Header::show(const Message &message) {
    if (message.kind == kind_ && std::strncmp(message.text, text_, sizeof text_ - 1) == 0) return;
    const float before = width_;
    kind_ = message.kind;
    std::snprintf(text_, sizeof text_, "%s", message.text);
    lay_out_message();
    const float width = std::max(before, width_) + 2;
    redraw({kRight - width, 0, width, kHeader.h});
}

// The size depends on what the title leaves free
void SettingsFrame::Header::lay_out_message() {
    static constexpr TextSize kSizes[] = {TextSize::k20, TextSize::k18, TextSize::k16};
    const float room = kContentWidth - text_width(info(section_).name, TextSize::k26, Weight::Wide) - kMessageGap;
    const Weight weight = message_weight(kind_);
    for (const TextSize size : kSizes) {
        if (size == TextSize::k20 && kind_ != MessageKind::Toast) continue;
        size_ = size;
        width_ = text_width(text_, size, weight);
        if (width_ < room) break;
    }
}

void SettingsFrame::Header::draw(Painter &painter) const {
    painter.text(info(section_).name, kContentX, kTitleY, {.size = TextSize::k26, .weight = Weight::Wide});
    painter.text(text_, kRight, kTitleY,
                 {.size = size_, .color = message_color(kind_), .align = Align::Right, .weight = message_weight(kind_)});
}

}  // namespace ui
