// One setting: name and note at the left, the control at the right.
#pragma once

#include <array>
#include <memory>
#include <span>

#include "widgets/key.h"
#include "widgets/slider.h"

namespace ui {

enum class RowType : uint8_t {
    Keys,    // Two or three options side by side
    List,    // Arrow keys on both sides of the chosen option
    Step,    // Minus key, value, plus key
    Slide,   // A long range
    Info,    // Only text
    Button,  // One wide key, with the text of the only option
};

// What never changes about a row. A section is a constexpr table of these
struct RowSpec {
    const char *label;
    const char *note = "";
    RowType type = RowType::Keys;
    std::span<const char *const> options = {};
    bool first_is_off = false;                                      // Grey instead of amber when chosen
    SliderRange range = {};                                         // Step and Slide
    void (*format)(int value, char *out, size_t size) = nullptr;    // Step and Slide
    bool touch_only = false;  // The knob does not change it: a turn by accident must not drop the link
};

// What a page of the settings shows: two columns of names with values. The rows of the left one come first
struct PageSpec {
    std::span<const RowSpec> rows;
    std::array<const char *, 2> headings = {};
    size_t left = 0;  // Rows in the left column
};

// The value of a row before the radio has told it
inline constexpr int kNotKnown = -1;

// Why something cannot be changed now
enum class Reason : uint8_t {
    None,
    Locked,
    OnAir,
    TransmitUnknown,
    NoArci,      // Nothing is heard from ARCI
    RemoteLost,  // The call to the radio unit is down
    RadioOff,
    ConnectionOn,  // To a radio unit. The header does not tell it, the row's neighbours do
};

// What a row shows now. Only the addresses of texts are kept and compared: they are constants, but for a note that is
// written anew in its place, which says so with note_version
struct RowValue {
    int value = 0;               // Number of the chosen option, or the level. Or kNotKnown
    const char *text = "";       // Info
    const char *note = nullptr;  // Instead of the one in the table
    uint32_t note_version = 0;   // Another one for each new text at the same address
    Reason reason = Reason::None;
    bool dead = false;           // Has no meaning now. Without this, a row with a reason still answers touch
    bool alarm = false;          // Something is wrong: red text
    bool operator==(const RowValue &) const = default;
};

// Of the space that the control takes at the right. The name and the note have the rest
float control_width(const RowSpec &spec);

// Of the keys of a row with options
inline constexpr size_t kMostOptionKeys = 3;
using OptionWidths = std::array<float, kMostOptionKeys>;
OptionWidths option_widths(const RowSpec &spec);

// The value as text, as the editor and the columns show it. A button has the text of its key
void value_text(const RowSpec &spec, const RowValue &value, char *out, size_t size);

using RowAction = Callback<int, int>;  // Number of the row and the wanted value, which is 0 for a button

class SettingRow final : public Part {
public:
    // The spec must stay in memory. index is only handed to the action
    void create(lv_obj_t *parent, float y, float height, const RowSpec &spec, int index, RowAction action);
    void show(const RowValue &value);

    // The knob. It does what a finger would do on the keys, but goes from the last option to the first one
    // speed: steps for each click of a Slide. Returns why there is nothing to turn, if that is known
    Reason turn(int clicks, int speed);
    void push();  // Only a Button answers

private:
    void draw(Painter &painter) const override;
    void create_controls();
    void show_controls();
    template <int kKey>
    static void on_key(void *row) { static_cast<SettingRow *>(row)->press(kKey); }
    static void on_slide(void *row, int value) { static_cast<SettingRow *>(row)->report(value); }
    void press(int key);
    void report(int value);
    bool can_step(int direction) const;
    int stepped(int direction) const;
    const char *note() const { return value_.note != nullptr ? value_.note : spec_->note; }
    Rect name_area() const;
    float slider_value_width() const;
    Rect value_area() const;

    const RowSpec *spec_ = nullptr;
    RowAction action_;
    int index_ = 0;
    RowValue value_;
    float middle_ = 0;
    Rect control_ = {};
    std::unique_ptr<Key[]> keys_;
    std::unique_ptr<Slider> slider_;
};

}  // namespace ui
