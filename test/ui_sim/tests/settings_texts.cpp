// Every name, note and option of the settings, also those that no picture shows: the space beside the control, the space
// in the key, and the characters in the fonts. With an argument it prints all of them.
#include <cstdio>
#include <set>
#include <string>
#include <utility>

#include "screen.h"
#include "settings/layout.h"
#include "settings/section_antennas.h"
#include "settings/section_audio.h"
#include "settings/section_cat.h"
#include "settings/section_cw.h"
#include "settings/section_display.h"
#include "settings/section_main_screen.h"
#include "settings/section_meters.h"
#include "theme/typography.h"

using namespace ui;

namespace {

constexpr float kSpaceBeforeControl = 8;
constexpr float kArrowWidth = 72;  // The widest one

int failures = 0;
bool print_all = false;
std::set<std::pair<std::string, std::string>> checked;  // Name of the row and text

void check_text(const RowSpec &spec, const char *text, TextSize size, Weight weight, float room) {
    if (*text == 0 || !checked.insert({spec.label, text}).second) return;
    const float width = text_width(text, size, weight);
    if (print_all) std::printf("%-22s %-44s %6.1f of %6.1f\n", spec.label, text, width, room);
    if (width > room) {
        failures++;
        std::printf("%s: \"%s\" is %.1f wide, there is room for %.1f\n", spec.label, text, width, room);
    }
    for (const char *rest = text; const uint32_t character = next_character(rest);) {
        lv_font_glyph_dsc_t glyph;
        if (lv_font_get_glyph_dsc(font(size, weight), &glyph, character, 0) && !glyph.is_placeholder) continue;
        failures++;
        std::printf("%s: U+%04X of \"%s\" is not in the font\n", spec.label, static_cast<unsigned>(character), text);
    }
}

void check_options(const RowSpec &spec) {
    const float width = control_width(spec), count = static_cast<float>(spec.options.size());
    for (const char *option : spec.options) {
        if (spec.type == RowType::List) {
            check_text(spec, option, TextSize::k24, Weight::Bold, width - 2 * kArrowWidth);
        } else {
            const float key = (width - settings_layout::kKeyGap * (count - 1)) / count;
            check_text(spec, option, TextSize::k16, Weight::Bold, key - Key::kTextMargin);
        }
    }
}

template <typename Values>
void check_rows(std::span<const RowSpec> specs, const Values &values) {
    if (specs.size() != values.size()) {
        failures++;
        std::printf("%zu rows, %zu values\n", specs.size(), values.size());
        return;
    }
    for (size_t i = 0; i < specs.size(); i++) {
        const RowSpec &spec = specs[i];
        const float room = settings_layout::kContentWidth - control_width(spec) - kSpaceBeforeControl;
        check_text(spec, spec.label, TextSize::k20, Weight::Bold, room);
        check_text(spec, spec.note, TextSize::k16, Weight::Medium, room);
        if (values[i].note != nullptr) check_text(spec, values[i].note, TextSize::k16, Weight::Medium, room);
        check_text(spec, values[i].text, TextSize::k22, Weight::Bold, control_width(spec));
        check_options(spec);
    }
}

void check_main_screen() {
    for (int option = 0; option < 3; option++) {
        const bool second = option > 0;
        check_rows(main_screen_specs(), main_screen_rows({.second_vfo_shown = static_cast<SecondVfoShown>(second),
                                                          .solid_filter = second,
                                                          .antenna_touch = static_cast<AntennaTouch>(second),
                                                          .meters_at_top = static_cast<MetersAtTop>(second),
                                                          .key_names_shown = static_cast<KeyNamesShown>(option)}));
    }
}

void check_cat() {
    constexpr std::optional<AutoInformation> kAuto[] = {{}, AutoInformation::Off, AutoInformation::On, AutoInformation::OnWithBackup};
    constexpr std::optional<TransverterOffset> kOffsets[] = {{}, TransverterOffset::Off, TransverterOffset::AddedByDisplay,
                                                             TransverterOffset::AddedByArci};
    constexpr std::optional<bool> kUpdates[] = {{}, false, true, true};
    constexpr RadioAccess kAccess[] = {{}, {.link = false}, {.power = false}, {.locked = true}};
    for (int i = 0; i < 4; i++) {
        for (const bool polling : {false, true}) {
            check_rows(cat_specs(), cat_rows({.auto_information = kAuto[i], .polling = polling, .arci_updates = kUpdates[i],
                                              .transverter = kOffsets[i], .radio = kAccess[i]}));
        }
    }
}

}  // namespace

int main(int count, char **) {
    print_all = count > 1;
    start_display();
    check_main_screen();
    check_cat();
    for (const bool on : {false, true}) check_rows(meters_specs(), meters_rows({.peak_hold = on}));
    check_rows(cw_specs(), cw_rows({}));
    check_rows(audio_specs(), audio_rows({}));
    for (const ScreenOff time : {ScreenOff::After5, ScreenOff::Never}) check_rows(display_specs(), display_rows({.screen_off = time}));
    for (const bool use : {false, true}) {
        for (const bool answers : {false, true}) {
            check_rows(antennas_specs(), antennas_rows({.use_switch = use, .switch_answers = answers}));
        }
    }
    std::printf("%zu texts, %d failures\n", checked.size(), failures);
    return failures > 0;
}
