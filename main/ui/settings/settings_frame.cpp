#include "settings/settings_frame.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "remote_built.h"
#include "widgets/knob_mark.h"
#include "settings/layout.h"

namespace ui {
namespace {

using namespace settings_layout;

struct SectionInfo {
    const char *name;
    Symbol symbol;
    lv_color_t symbol_color;
};

// In the order of Section
constexpr SectionInfo kSections[] = {
    {"Display", Symbol::Display, color::kMeasure},
    {"Audio", Symbol::Audio, color::kReceive},
    {"CW", Symbol::Cw, color::kReceive},
    {"Waterfall", Symbol::Meters, color::kValue},  // A waterfall is drawn instead of the symbol
    {"Antennas", Symbol::Antennas, color::kFilter},
    {"Macros", Symbol::Macros, color::kOn},
    {"Remote", Symbol::Cat, color::kMeasure},  // A globe is drawn instead of the symbol
    {"CAT & system", Symbol::Cat, color::kReceive},
};
static_assert(std::size(kSections) == kSectionCount);

constexpr const SectionInfo &info(Section section) { return kSections[static_cast<size_t>(section)]; }

constexpr float kSymbolX = 28, kNameX = 48;  // The center of the symbol, the start of the name
constexpr float kNameRoom = 200 - kNameX;    // A longer name would crowd the right edge, and gets narrower letters
constexpr TextSize kNameSizes[] = {TextSize::k18};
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

// Signal tracks running down: short dashes under each other, with uneven gaps. In cells of two units, which are
// whole pixels on both boards
void draw_waterfall(Painter &painter, float cx, float cy, lv_color_t color) {
    constexpr struct {
        uint8_t column, row, width, height;
    } kDashes[] = {
        {0, 1, 1, 3},  {0, 6, 1, 1},  {0, 8, 1, 2},                 // A weak signal
        {3, 0, 2, 2},  {3, 3, 2, 4},  {3, 8, 2, 3},                 // A strong one
        {7, 0, 1, 1},  {7, 2, 1, 2},  {7, 7, 1, 4},  {10, 3, 1, 3}, {10, 9, 1, 1},
    };
    constexpr float kCell = 2, kHalf = 11;
    const float left = std::round(cx) - kHalf, top = std::round(cy) - kHalf;
    for (const auto &dash : kDashes) {
        painter.rect({left + kCell * dash.column, top + kCell * dash.row, kCell * dash.width, kCell * dash.height}, color);
    }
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
    const bool client = kRemoteBuilt && with_remote;
    size_t items = 0;
    for (size_t i = 0; i < kSectionCount; i++) items += in_menu(static_cast<Section>(i), client);
    item_count_ = 0;
    bool line[kSectionCount + 1] = {};  // Above each item of this menu
    for (size_t i = 0; i < kSectionCount; i++) {
        const auto section = static_cast<Section>(i);
        // The line of a page that is left out stays, above the page that follows
        if (set_apart(section)) line[item_count_] = true;
        if (!in_menu(section, client)) continue;
        items_[item_count_].create(screen, section, item_count_, items, open_);
        item_count_++;
    }
    for (size_t i = 0; i < item_count_; i++) items_[i].set_lines(line[i], line[i + 1]);
    header_.create(screen);
}

void SettingsFrame::show_section(Section section) {
    show_knob(section, true);
    header_.show_title(info(section).name);
}

void SettingsFrame::show_knob(Section section, bool here) {
    for (size_t i = 0; i < item_count_; i++) {
        const bool open = items_[i].section() == section;
        items_[i].show(open, open && here);
    }
}

Section SettingsFrame::next(Section section, int clicks) const {
    int place = 0;
    while (place + 1 < item_count_ && items_[place].section() != section) place++;
    return items_[wrapped(place + clicks, item_count_)].section();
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

void SettingsFrame::MenuItem::create(lv_obj_t *screen, Section section, size_t place, size_t items,
                                     const Callback<Section> &open) {
    section_ = section;
    const float height = (kHeight - kHeaderHeight) / static_cast<float>(items);
    area_ = {0, kHeaderHeight + static_cast<float>(place) * height, kMenuWidth, height};
    action_ = &open;
    create_part(screen, area_);
    set_action(Trigger::Press, {on_press, this});
}

void SettingsFrame::MenuItem::set_lines(bool above, bool below) {
    line_above_ = above;
    line_below_ = below;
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
    if (only_bar) redraw({0, area_.y, kKnobMarkWidth, area_.h});
    else redraw();
}

void SettingsFrame::MenuItem::draw(Painter &painter) const {
    const float y = area_.y, height = area_.h;
    painter.rect(area_, open_ ? color::kKey : color::kPanel);
    if (bar_) painter.rect({0, y, kKnobMarkWidth, height}, color::kOn);
    // A line above an item covers the last pixel of the item before it, so both draw their share of it
    if (line_above_) painter.rect({16, y - 1, kMenuWidth - 32, kLineHeight}, color::kLine);
    if (line_below_) painter.rect({16, y + height - 1, kMenuWidth - 32, kLineHeight}, color::kLine);
    if (kRemoteBuilt && section_ == Section::Remote) {
        draw_globe(painter, kSymbolX, y + height / 2, info(section_).symbol_color);
    } else if (kSoundBuilt && section_ == Section::Waterfall) {
        draw_waterfall(painter, kSymbolX, y + height / 2, info(section_).symbol_color);
    } else {
        painter.symbol(info(section_).symbol, kSymbolX, y + height / 2, SymbolSize::k24, info(section_).symbol_color);
    }
    const char *name = info(section_).name;
    const Letters letters = fitting_letters(name, kNameRoom, kNameSizes);
    painter.text(name, kNameX, y + height / 2,
                 {.size = letters.size, .color = open_ ? color::kValue : color::kIdle, .weight = letters.weight});
}

void SettingsFrame::Header::create(lv_obj_t *screen) { create_part(screen, kHeader); }

void SettingsFrame::Header::show_title(const char *title) {
    if (title == title_) return;  // Each page has its own constant
    title_ = title;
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
    const float room = kContentWidth - text_width(title_, TextSize::k26, Weight::Wide) - kMessageGap;
    const Weight weight = message_weight(kind_);
    for (const TextSize size : kSizes) {
        if (size == TextSize::k20 && kind_ != MessageKind::Toast) continue;
        size_ = size;
        width_ = text_width(text_, size, weight);
        if (width_ < room) break;
    }
}

void SettingsFrame::Header::draw(Painter &painter) const {
    painter.text(title_, kContentX, kTitleY, {.size = TextSize::k26, .weight = Weight::Wide});
    painter.text(text_, kRight, kTitleY,
                 {.size = size_, .color = message_color(kind_), .align = Align::Right, .weight = message_weight(kind_)});
}

}  // namespace ui
