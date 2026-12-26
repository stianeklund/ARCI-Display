// Settings > Antennas: a key for each antenna, and below them the row for the antenna switch.
// Without the switch, or without its answer, the keys are the two connectors on the radio.
#pragma once

#include <array>

#include "settings/radio_access.h"
#include "settings/settings_frame.h"

namespace ui {

inline constexpr int kSwitchAntennas = 8;

// What a touch reports. Only the first one is a row, the others are the keys above it
enum class AntennasRow : uint8_t {
    UseSwitch,
    SwitchAntenna,  // The value is 1 to 8
    RadioAntenna,   // The value is 0 for ANT 1, 1 for ANT 2
};

struct AntennasValues {
    bool use_switch = false;
    bool switch_answers = false;
    int switch_antenna = 0;                           // The chosen one, 1 to 8, or 0
    std::array<const char *, kSwitchAntennas> names = {};  // Copied
    std::array<bool, kSwitchAntennas> available = {};      // As the switch tells it for the present band
    int radio_antenna = kNotKnown;                    // 0 for ANT 1, 1 for ANT 2
    RadioAccess radio = {};

    bool switch_chooses() const { return use_switch && switch_answers; }
};

std::array<RowValue, 1> antennas_rows(const AntennasValues &values);
Message antennas_message(const AntennasValues &values);

// Everything below the header. Deleting it empties the page
class AntennasPage final : public Part {
public:
    void create(lv_obj_t *screen, RowAction action);
    void show(const AntennasValues &values);

private:
    struct AntennaKey {
        static void on_press(void *key);

        const AntennasPage *page = nullptr;
        int number = 0;
        bool chosen = false;
        Key key;
    };

    void draw(Painter &painter) const override;
    void create_keys(bool of_switch);
    bool ignores_touch() const;

    RowAction action_;
    bool of_switch_ = false;
    uint32_t changed_at_ = 0;  // When the keys became those of the switch or of the radio, under a finger perhaps
    bool changed_ = false;
    std::unique_ptr<AntennaKey[]> keys_;
    SettingRow row_;
};

}  // namespace ui
