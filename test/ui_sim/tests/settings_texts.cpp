// Every name, note and option of the settings, also those that no picture shows: the space beside the control, the space
// in the key, and the characters in the fonts. With an argument it prints all of them.
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <tuple>

#include "screen.h"
#include "settings/layout.h"
#include "settings/section_antennas.h"
#include "settings/section_audio.h"
#include "settings/section_cat.h"
#include "settings/section_cw.h"
#include "settings/section_display.h"
#include "settings/section_remote.h"
#include "settings/section_remote_levels.h"
#include "settings/section_waterfall.h"
#include "settings/settings_screen.h"
#include "theme/typography.h"

using namespace ui;

namespace {

constexpr float kSpaceBeforeControl = 8;
constexpr float kArrowWidth = 72;  // The widest one
constexpr float kSpaceInOptionKey = 15.9f;  // Both sides together. Rounded down
constexpr float kNarrowestKey = 74;

int failures = 0;
bool print_all = false;
std::set<std::tuple<std::string, std::string, float>> checked;  // Name of the row, text and the room for it

void check(bool good, const RowSpec &spec, const char *what) {
    if (good) return;
    failures++;
    std::printf("%s: %s\n", spec.label, what);
}

void check_text(const RowSpec &spec, const char *text, TextSize size, Weight weight, float room) {
    if (*text == 0 || !checked.insert({spec.label, text, room}).second) return;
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
    if (spec.type == RowType::List) {
        for (const char *option : spec.options) check_text(spec, option, TextSize::k24, Weight::Wide, control_width(spec) - 2 * kArrowWidth);
    } else if (spec.type == RowType::Button) {
        check_text(spec, spec.options[0], TextSize::k20, Weight::Wide, control_width(spec) - Key::kTextMargin);
    } else if (spec.type == RowType::Keys) {
        const OptionWidths widths = option_widths(spec);
        float right = -settings_layout::kKeyGap;
        for (size_t i = 0; i < spec.options.size(); i++) {
            const TextSize size = spec.options.size() > 3 ? TextSize::k16 : TextSize::k18;  // As setting_row.cpp has them
            check_text(spec, spec.options[i], size, Weight::Wide, widths[i] - kSpaceInOptionKey);
            right += settings_layout::kKeyGap + widths[i];
            check(widths[i] >= kNarrowestKey, spec, "a key is too narrow for a finger");
        }
        check(std::abs(right - control_width(spec)) < 0.01f, spec, "the keys do not fill the control");
    }
}

// The row in its column: the name and the longest value it can show, side by side
void check_column(const RowSpec &spec, const RowValue &now) {
    using namespace settings_layout;
    const float room = kColumnWidth - 2 * kTextInset - kLeastGap - text_width(spec.label, TextSize::k18, Weight::Wide);
    const auto check_value = [&](const RowValue &value) {
        char text[32];
        value_text(spec, value, text, sizeof text);
        check_text(spec, text, TextSize::k18, Weight::Wide, room);
    };
    // A name that the user gave is cut when it is too long
    if (spec.type == RowType::Info) check_value(now);
    if (spec.type == RowType::Button) check_value({});
    if (spec.type == RowType::Keys || spec.type == RowType::List) {
        for (int i = 0; i < static_cast<int>(spec.options.size()); i++) check_value({.value = i});
    }
    if (spec.type == RowType::Step || spec.type == RowType::Slide) {
        for (int i = spec.range.min; i <= spec.range.max; i += spec.range.step) check_value({.value = i});
    }
    check_value({.value = kNotKnown});
}

template <typename Values>
void check_rows(const PageSpec &page, const Values &values) {
    if (page.rows.size() != values.size()) {
        failures++;
        std::printf("%zu rows, %zu values\n", page.rows.size(), values.size());
        return;
    }
    for (size_t i = 0; i < page.rows.size(); i++) {
        const RowSpec &spec = page.rows[i];
        const float room = settings_layout::kContentWidth - control_width(spec) - kSpaceBeforeControl;
        check_text(spec, spec.label, TextSize::k20, Weight::Wide, room);
        check_text(spec, spec.note, TextSize::k16, Weight::Medium, room);
        if (values[i].note != nullptr) check_text(spec, values[i].note, TextSize::k16, Weight::Medium, room);
        check_text(spec, values[i].text, TextSize::k22, Weight::Wide, control_width(spec));
        check_options(spec);
        check_column(spec, values[i]);
    }
    for (const char *heading : page.headings) {
        check_text(page.rows[0], heading, TextSize::k16, Weight::Medium, settings_layout::kColumnWidth);
    }
}

// The complete list of names on every page, left column | right column, in each kind of build
void test_page_labels() {
    struct Page {
        Section section;
        const char *labels;
    };
    constexpr const char *kDisplay =
        "SCREEN: Brightness, Screen off after, Wake on transmit, VFO B, Filter style, ANT button, F-key labels | "
        "METERS: Meter layout, Beside the filter, S-meter smoothing, Peak hold, PEP peak, Peak decay";
    constexpr const char *kCat =
        "CAT: Radio link, AI mode, CAT polling, ARCI updates | SYSTEM: Transverter offset, Restart display";
    constexpr Page kWithout[] = {
        {Section::Display, kDisplay},
        {Section::Audio, "TRANSMIT: FM mic gain, Radio USB TX, ACC2 TX audio | RECEIVE: Radio USB RX, ACC2 RX audio"},
        {Section::Cw, "KEYING & SPLIT: Auto filter A/B | SIDETONE: Sidetone volume, CW pitch"},
        {Section::Waterfall, ""},
        {Section::Antennas, ""},
        {Section::Macros, ""},
        {Section::Remote, ""},
        {Section::Cat, kCat},
    };
    constexpr const char *kAudioClient =
        "THIS DISPLAY: Speaker volume, Mic gain, Speaker in LISTEN, Full duplex, PTT-off mute delay | "
        "RADIO: FM mic gain, Radio USB RX, Radio USB TX, ACC2 RX audio, ACC2 TX audio";
    constexpr const char *kAudioClientUsb =
        "THIS DISPLAY: Speaker volume, PC USB volume, Mic gain, Speaker in LISTEN, PC USB in LISTEN, Full duplex, "
        "PTT-off mute delay | RADIO: FM mic gain, Radio USB RX, Radio USB TX, ACC2 RX audio, ACC2 TX audio";
    constexpr const char *kCwClient =
        "KEYING & SPLIT: Keyer speed, KEY jack, Auto filter A/B | SIDETONE: Radio volume, Radio CW pitch, "
        "Display volume, Display pitch";
    constexpr const char *kWaterfallClient =
        "VIEW: Waterfall, Deck size, Colors, Speed, TX waveform, SSB view in LISTEN | "
        "SIGNAL: Gain, Contrast, Averaging, Flatten, Noise cleaning";
    constexpr const char *kRemote =
        "CONNECTION: Connection, Profile, Radio unit, Connect at start | TIMING: RX jitter delay, Key delay, "
        "TX time limit";
    for (const bool client : {false, true}) {
        for (const bool usb_sound : {false, true}) {
            for (const Page &expected : kWithout) {
                std::string want = expected.labels;
                if (client && expected.section == Section::Waterfall) want = kWaterfallClient;
                if (client && expected.section == Section::Audio) want = usb_sound ? kAudioClientUsb : kAudioClient;
                if (client && expected.section == Section::Cw) {
                    want = std::string(kCwClient) + (usb_sound ? ", PC USB sidetone" : "");
                }
                if (client && expected.section == Section::Remote) want = kRemote;
                const PageSpec page = page_of(expected.section, client, usb_sound);
                std::string names;
                for (size_t i = 0; i < page.rows.size(); i++) {
                    if (i == 0) names = std::string(page.headings[0]) + ": ";
                    else if (i == page.left) names += std::string(" | ") + page.headings[1] + ": ";
                    else names += ", ";
                    names += page.rows[i].label;
                }
                if (names != want) {
                    failures++;
                    std::printf("section %d, client %d, USB sound %d:\n  %s\nnot\n  %s\n",
                                static_cast<int>(expected.section), client, usb_sound, names.c_str(), want.c_str());
                }
            }
        }
    }
}

// The antennas have a page of their own, with rows as before
void check_antennas(const AntennasValues &antennas) {
    const auto specs = antennas_specs();
    const auto values = antennas_rows(antennas);
    for (size_t i = 0; i < values.size(); i++) {
        const RowSpec &spec = specs[i];
        const float room = settings_layout::kContentWidth - control_width(spec) - kSpaceBeforeControl;
        check_text(spec, spec.label, TextSize::k20, Weight::Wide, room);
        check_text(spec, spec.note, TextSize::k16, Weight::Medium, room);
        if (values[i].note != nullptr) check_text(spec, values[i].note, TextSize::k16, Weight::Medium, room);
        check_options(spec);
    }
}

// The rows of the pages Display and Waterfall
void check_display_and_waterfall() {
    for (int option = 0; option < 4; option++) {
        const bool second = option > 0;
        check_rows(display_page(),
                   display_rows({.second_vfo_shown = static_cast<SecondVfoShown>(second),
                                 .solid_filter = second,
                                 .antenna_touch = static_cast<AntennaTouch>(second),
                                 .key_names_shown = static_cast<KeyNamesShown>(option),
                                 .meters_at_top = static_cast<MetersAtTop>(second),
                                 .peak_hold = second}));
    }
    for (const ScreenOff time : {ScreenOff::After5, ScreenOff::Never}) {
        check_rows(display_page(), display_rows({.screen_off = time}));
    }
    // Beside the filter, and why there is no room for it
    for (const BesideFilter beside : {BesideFilter::Signal, BesideFilter::LastTx}) {
        for (const MetersAtTop meters : {MetersAtTop::OneLarge, MetersAtTop::Three}) {
            for (const bool at_top : {false, true}) {
                check_rows(display_page(), display_rows({.meters_at_top = meters, .beside_filter = beside,
                                                         .frequency_at_top = at_top}));
            }
        }
    }
    // The deck size has a note of its own without the small waterfall
    for (const Waterfall waterfall : {Waterfall::Off, Waterfall::Small, Waterfall::Large}) {
        for (const DeckSize deck : {DeckSize::Slim, DeckSize::Tall}) {
            check_rows(waterfall_page(true), waterfall_rows({.waterfall = waterfall, .deck_size = deck}, true));
        }
    }
    // A program with its own sound has no key LISTEN, so no row about it
    check_rows(waterfall_page(false), waterfall_rows({.waterfall = Waterfall::Large}, false));
    if (waterfall_page(false).rows.size() != kWaterfallRows - 1) {
        failures++;
        std::printf("the page without LISTEN has not one row less\n");
    }
    // Flatten has a note of its own for AUTO
    for (const SoundFlatten flatten : kSoundFlattens) {
        check_rows(waterfall_page(true), waterfall_rows({.waterfall = Waterfall::Large, .sound_flatten = flatten}, true));
    }
    // TX waveform has notes of its own without Waterfall, and with it on and off
    for (const Waterfall waterfall : {Waterfall::Off, Waterfall::Small, Waterfall::Large}) {
        for (const bool on : {false, true}) {
            check_rows(waterfall_page(true),
                       waterfall_rows({.waterfall = waterfall,
                                       .sound_colors = static_cast<SoundColors>(on),
                                       .sound_speed = on ? SoundSpeed::Slow : SoundSpeed::Fast,
                                       .tx_wave = on,
                                       .listen_view = on ? ListenView::Wide : ListenView::Voice,
                                       .sound_gain_db = on ? -kSoundGainMost : kSoundGainMost,
                                       .sound_contrast = on ? kSoundContrastMost : 0,
                                       .sound_averaging = on ? SoundAveraging::Medium : SoundAveraging::Off,
                                       .sound_flatten = on ? SoundFlatten::On : SoundFlatten::Off}, true));
        }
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
            check_rows(cat_page(), cat_rows({.auto_information = kAuto[i], .polling = polling, .arci_updates = kUpdates[i],
                                              .transverter = kOffsets[i], .radio = kAccess[i]}));
        }
    }
}

}  // namespace

int main(int count, char **) {
    print_all = count > 1;
    start_display();
    check_display_and_waterfall();
    check_cat();
    check_rows(cw_page(), cw_rows({}));
    check_rows(audio_page(), audio_rows({}));
    for (const bool usb_sound : {false, true}) {
        RemoteData client;
        client.usb_sound = usb_sound;
        check_rows(cw_client_page(usb_sound), cw_client_rows({}, client));
        const PageSpec audio = audio_client_page(usb_sound);
        for (const ListenSound where : {ListenSound::Filtered, ListenSound::Wide}) {
            const auto values = audio_client_rows({.listen_speaker = where, .listen_usb = where}, client);
            check_rows(audio, values);
        }
    }
    check_rows(remote_page(), remote_rows({}));
    test_page_labels();
    for (const bool use : {false, true}) {
        for (const bool answers : {false, true}) {
            check_antennas({.use_switch = use, .switch_answers = answers});
        }
    }
    std::printf("%zu texts, %d failures\n", checked.size(), failures);
    return failures > 0;
}
