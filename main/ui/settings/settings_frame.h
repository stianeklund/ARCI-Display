// What all settings pages share: the menu with CLOSE at the left, the title and a message at the top.
#pragma once

#include <array>
#include <span>

#include "settings/setting_row.h"
#include "theme/icons.h"
#include "widgets/key.h"

namespace ui {

enum class Section : uint8_t { MainScreen, Meters, Display, Antennas, Cw, Audio, Macros, Cat };
inline constexpr size_t kSectionCount = 8;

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
    void create(lv_obj_t *screen, Callback<Section> open, Action close);
    void show_section(Section section);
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
        void create(lv_obj_t *screen, Section section, const Callback<Section> &open);
        void show(bool open);

    private:
        void draw(Painter &painter) const override;
        static void on_press(void *item);

        Section section_ = Section::MainScreen;
        bool open_ = false;
        const Callback<Section> *action_ = nullptr;
        ShapeMask icon_;
    };

    class Header final : public Part {
    public:
        void create(lv_obj_t *screen);
        void show(Section section);
        void show(const Message &message);

    private:
        void draw(Painter &painter) const override;
        void lay_out_message();

        Section section_ = Section::MainScreen;
        char text_[48] = {};
        MessageKind kind_ = MessageKind::Note;
        TextSize size_ = TextSize::k18;
        float width_ = 0;
    };

    Callback<Section> open_;
    MenuHead menu_head_;
    Key close_;
    std::array<MenuItem, kSectionCount> items_;
    Header header_;
};

}  // namespace ui
