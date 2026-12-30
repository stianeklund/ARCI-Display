// What all settings pages share: the menu with CLOSE at the left, the title and a message at the top.
#pragma once

#include <array>
#include <span>

#include "settings/setting_row.h"
#include "widgets/key.h"

namespace ui {

// The pages in the order of the menu. Only a build with the client of a radio unit has Remote
enum class Section : uint8_t { Display, Audio, Cw, Meters, Antennas, Macros, Remote, Cat };
inline constexpr size_t kSectionCount = 7;  // Without Remote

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
        void create(lv_obj_t *screen, Section section, const char *name, size_t place, size_t items,
                    const Callback<Section> &open);
        void set_lines(bool above, bool below);  // Of the menu, before it is drawn
        Section section() const { return section_; }
        void show(bool open, bool bar);

    private:
        void draw(Painter &painter) const override;
        static void on_press(void *item);

        Section section_ = Section::Display;
        const char *name_ = "";
        Rect area_ = {};
        bool line_above_ = false;
        bool line_below_ = false;
        bool open_ = false;
        bool bar_ = false;
        const Callback<Section> *action_ = nullptr;
    };

    bool has_remote() const { return item_count_ > kSectionCount; }
    Section section_at(size_t place) const;
    size_t place_of(Section section) const;
    bool line_above(Section section) const;
    const char *name_of(Section section) const;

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
    std::array<MenuItem, kSectionCount + 1> items_;
    uint8_t item_count_ = kSectionCount;
    Header header_;
};

}  // namespace ui
