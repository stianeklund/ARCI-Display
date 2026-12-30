// What all settings pages share: the menu with CLOSE at the left, the title and a message at the top.
#pragma once

#include <array>
#include <span>

#include "settings/setting_row.h"
#include "sound_built.h"
#include "widgets/key.h"

namespace ui {

// The pages in the order of the menu. Waterfall is about the sound, Remote about the client of a radio unit
enum class Section : uint8_t { Display, Audio, Cw, Waterfall, Antennas, Macros, Remote, Cat };
inline constexpr size_t kSectionCount = 8;
inline constexpr size_t kClientSections = 2;  // Those that only the client brings

// A line stands above each of these in the menu
constexpr bool set_apart(Section section) { return section == Section::Waterfall || section == Section::Remote; }

// Whether the menu has the page. client: it has those of the client of a radio unit
constexpr bool in_menu(Section section, bool client) {
    if (section == Section::Waterfall) return client || kSoundOfHost;
    return section != Section::Remote || client;
}

// Replaces the word "Settings" above the menu
enum class StateMark : uint8_t { None, Transmit, LinkLost };
void draw_state_mark(Painter &painter, StateMark mark);

enum class MessageKind : uint8_t {
    Note,
    Warning,
    Toast,  // The answer to a touch, for a short time
};

struct Message {
    const char *text = "";
    MessageKind kind = MessageKind::Note;
};

// Tells why keys are dim, or nothing when all rows can be changed
Message message_for(std::span<const RowValue> rows);

class SettingsFrame {
public:
    void create(lv_obj_t *screen, Callback<Section> open, Action close, bool with_remote = false);
    void show_section(Section section);
    // The knob in the menu, also before the section is open. here: the bar is at this item, and not in the page
    void show_knob(Section section, bool here);
    Section next(Section section, int clicks) const;
    void show_mark(StateMark mark) { menu_head_.show(mark); }
    void show_message(const Message &message) { header_.show(message); }

private:
    class MenuHead final : public Part {
    public:
        void create(lv_obj_t *screen);
        void show(StateMark mark);

    private:
        void draw(Painter &painter) const override;
        StateMark mark_ = StateMark::None;
    };

    class MenuItem final : public Part {
    public:
        // place: from the top of the menu, which shares its height among the items
        void create(lv_obj_t *screen, Section section, size_t place, size_t items, const Callback<Section> &open);
        void set_lines(bool above, bool below);  // Of the menu, before it is drawn
        Section section() const { return section_; }
        void show(bool open, bool bar);

    private:
        void draw(Painter &painter) const override;
        static void on_press(void *item);

        Section section_ = Section::Display;
        Rect area_ = {};
        bool line_above_ = false;
        bool line_below_ = false;
        bool open_ = false;
        bool bar_ = false;
        const Callback<Section> *action_ = nullptr;
    };

    class Header final : public Part {
    public:
        void create(lv_obj_t *screen);
        void show_title(const char *title);
        void show(const Message &message);

    private:
        void draw(Painter &painter) const override;
        void lay_out_message();

        const char *title_ = "";
        char text_[48] = {};
        MessageKind kind_ = MessageKind::Note;
        TextSize size_ = TextSize::k18;
        float width_ = 0;
    };

    Callback<Section> open_;
    MenuHead menu_head_;
    Key close_;
    std::array<MenuItem, kSectionCount> items_;  // Those of this menu, from the top
    uint8_t item_count_ = 0;
    Header header_;
};

}  // namespace ui
