#include "settings/settings_frame.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "remote_built.h"
#include "settings/knob_mark.h"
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
constexpr SectionInfo kSections[] = {
    {"Main screen", Symbol::MainScreen, color::kValue},
    {"Meters", Symbol::Meters, color::kMeasure},
    {"Display", Symbol::Display, color::kMeasure},
    {"Antennas", Symbol::Antennas, color::kFilter, true},
    {"CW", Symbol::Cw, color::kReceive},
    {"Audio levels", Symbol::Audio, color::kReceive},
    {"Macros", Symbol::Macros, color::kOn, true},
    {"CAT & transverter", Symbol::Cat, color::kReceive},
    {"Remote", Symbol::Cat, color::kMeasure, true},  // A globe is drawn instead of the symbol
};
static_assert(std::size(kSections) == kSectionCount + 1);

constexpr const SectionInfo &info(Section section) { return kSections[static_cast<size_t>(section)]; }

constexpr float item_height(size_t items) { return (kHeight - kHeaderHeight) / items; }
constexpr float item_y(Section section, size_t items) {
    return kHeaderHeight + static_cast<float>(section) * item_height(items);
}

constexpr float kSymbolX = 28, kNameX = 48;  // The centre of the symbol, the start of the name
constexpr Rect kMark = {16, 13, 50, 30};
constexpr Rect kMenuHead = {0, 0, kMenuWidth, kHeaderHeight};
constexpr Rect kCloseKey = {kMenuWidth - 108, 6, 100, 44};
constexpr Rect kCloseTouch = {kMenuWidth - 116, 0, 116, kHeaderHeight - 2};
constexpr Rect kHeader = {kContentX, 0, kContentWidth, 50};
constexpr float kRight = kContentX + kContentWidth;
constexpr float kMessageGap = 20;

constexpr float kGlobeRadius = 10;

// Its circle, one meridian and the equator
void draw_globe(Painter &painter, float cx, float cy, lv_color_t color) {
    constexpr int kSteps = 16;
    constexpr float kOuter = 5.4f, kInner = 3.6f, kPi = 3.14159f;
    static ShapeMask globe;  // The item does not move, so it is made once. Drawing needs it after the return
    if (globe.empty()) {
        globe.reset({cx - kGlobeRadius - 2, cy - kGlobeRadius - 2, 2 * kGlobeRadius + 4, 2 * kGlobeRadius + 4});
        globe.add_ring({cx, cy}, kGlobeRadius, 2);
        for (const float side : {-1.0f, 1.0f}) {
            Point half[2 * (kSteps + 1)];
            for (int i = 0; i <= kSteps; i++) {
                const float angle = (static_cast<float>(i) / kSteps - 0.5f) * kPi;
                const float y = cy + (kGlobeRadius - 0.6f) * std::sin(angle);
                half[i] = {cx + side * kOuter * std::cos(angle), y};
                half[2 * kSteps + 1 - i] = {cx + side * kInner * std::cos(angle), y};
            }
            globe.add_polygon(half, std::size(half));
        }
    }
    painter.mask(globe, color);
    painter.rect({cx - kGlobeRadius + 1, cy - 0.9f, 2 * kGlobeRadius - 2, 1.8f}, color);
}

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
            case Reason::NoArci: return {"No ARCI: dim keys cannot be changed", MessageKind::Warning};
            case Reason::RemoteLost: return {"Remote lost: dim keys cannot be changed", MessageKind::Warning};
            case Reason::RadioOff: return {"Radio off: dim keys cannot be changed", MessageKind::Note};
            case Reason::ConnectionOn: break;
        }
    }
    return {};
}

void SettingsFrame::create(lv_obj_t *screen, Callback<Section> open, Action close, bool with_remote) {
    open_ = open;
    menu_head_.create(screen);
    close_.create(screen, kCloseKey, kCloseTouch);
    close_.set_text("CLOSE");
    close_.set_action(Trigger::Press, close);
    const size_t items = kSectionCount + (kRemoteBuilt && with_remote ? 1 : 0);
    item_count_ = static_cast<uint8_t>(items);
    for (size_t i = 0; i < items; i++) items_[i].create(screen, static_cast<Section>(i), items, open_);
    header_.create(screen);
}

void SettingsFrame::show_section(Section section) {
    show_knob(section, true);
    header_.show(section);
}

void SettingsFrame::show_knob(Section section, bool here) {
    for (size_t i = 0; i < item_count_; i++) {
        const bool open = static_cast<Section>(i) == section;
        items_[i].show(open, open && here);
    }
}

Section SettingsFrame::next(Section section, int clicks) const {
    return static_cast<Section>(wrapped(static_cast<int>(section) + clicks, item_count_));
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

void SettingsFrame::MenuItem::create(lv_obj_t *screen, Section section, size_t items, const Callback<Section> &open) {
    section_ = section;
    items_ = static_cast<uint8_t>(items);
    action_ = &open;
    create_part(screen, {0, item_y(section, items), kMenuWidth, item_height(items)});
    set_action(Trigger::Press, {on_press, this});
}

void SettingsFrame::MenuItem::on_press(void *context) {
    const MenuItem &item = *static_cast<MenuItem *>(context);
    (*item.action_)(item.section_);
}

void SettingsFrame::MenuItem::show(bool open, bool bar) {
    if (open == open_ && bar == bar_) return;
    const bool only_bar = open == open_;
    open_ = open;
    bar_ = bar;
    if (only_bar) redraw({0, item_y(section_, items_), kKnobMarkWidth, item_height(items_)});
    else redraw();
}

void SettingsFrame::MenuItem::draw(Painter &painter) const {
    const float y = item_y(section_, items_), height = item_height(items_);
    painter.rect({0, y, kMenuWidth, height}, open_ ? color::kKey : color::kPanel);
    if (bar_) painter.rect({0, y, kKnobMarkWidth, height}, color::kOn);
    // A line above an item covers the last pixel of the item before it, so both draw their share of it
    const size_t next = static_cast<size_t>(section_) + 1;
    if (info(section_).line_above) painter.rect({16, y - 1, kMenuWidth - 32, kLineHeight}, color::kLine);
    if (next < items_ && kSections[next].line_above) {
        painter.rect({16, y + height - 1, kMenuWidth - 32, kLineHeight}, color::kLine);
    }
    if (kRemoteBuilt && section_ == Section::Remote) {
        draw_globe(painter, kSymbolX, y + height / 2, info(section_).symbol_color);
    } else {
        painter.symbol(info(section_).symbol, kSymbolX, y + height / 2, SymbolSize::k24, info(section_).symbol_color);
    }
    painter.text(info(section_).name, kNameX, y + height / 2,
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
