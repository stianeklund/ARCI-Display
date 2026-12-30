#include "settings/section_display.h"

#include <cstdio>

namespace ui {
namespace {

constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kTimes[] = {"5 min", "10 min", "15 min", "30 min", "Never"};
constexpr const char *kRestart[] = {"RESTART"};
// The options stand in the order of the choices
constexpr const char *kSecondVfo[] = {"SPLIT ONLY", "ALWAYS"};
constexpr const char *kFilter[] = {"OUTLINE", "SOLID"};
constexpr const char *kAntennaKey[] = {"OFF", "ON"};
constexpr const char *kKeyNames[] = {"OFF", "PRESS", "PRESS + HOLD", "TOUCH KEY"};
constexpr const char *kDeckSize[] = {"SLIM", "TALL"};
constexpr const char *kColors[] = {"BLUE", "CLASSIC"};

constexpr const char *kSecondVfoNotes[] = {"Only while SPLIT is on", "Also with SPLIT off"};
constexpr const char *kAntennaKeyNotes[] = {"ANT only shows the antenna", "Tap ANT to choose"};
constexpr const char *kKeyNamesNotes[] = {"No names above F1-F6", "Macros above F1-F6",
                                          "Two lines: press, hold", "F-KEYS key at the top"};
constexpr const char *kDeckSizeNotes[] = {"One line, more waterfall", "Two lines with headings"};
constexpr const char *kColorsNotes[] = {"Noise black, signals blue and white", "Noise dark blue, signals to red"};

void format_percent(int value, char *out, size_t size) { std::snprintf(out, size, "%d %%", value); }

// In the order of DisplayRow
constexpr RowSpec kRows[kDisplayRows] = {
    {.label = "Brightness", .type = RowType::Slide, .range = {5, 100, 1}, .format = format_percent},
    {.label = "Screen off after", .note = "Without touch, keys or knobs", .type = RowType::List, .options = kTimes},
    {.label = "Wake on transmit", .note = "Also starts the time above again", .options = kOffOn, .first_is_off = true},
    {.label = "Restart display", .note = "ARCI and the radio keep running", .type = RowType::Button, .options = kRestart},
    {.label = "VFO B", .options = kSecondVfo},
    {.label = "Filter style", .options = kFilter},
    {.label = "ANT button", .options = kAntennaKey, .first_is_off = true},
    {.label = "F-key labels", .options = kKeyNames, .first_is_off = true},
    {.label = "Deck size", .options = kDeckSize},
    {.label = "Waterfall colors", .options = kColors},
};

template <typename Choice, size_t kCount>
RowValue with_note(Choice choice, const char *const (&notes)[kCount]) {
    const int value = static_cast<int>(choice);
    return {.value = value, .note = notes[value]};
}

}  // namespace

PageSpec display_page(bool client) {
    const size_t rows = client ? kDisplayRows : static_cast<size_t>(DisplayRow::DeckSize);
    return {std::span(kRows).first(rows), {"SCREEN", "LAYOUT"}, static_cast<size_t>(DisplayRow::SecondVfo)};
}

std::array<RowValue, kDisplayRows> display_rows(const DisplayValues &values) {
    const bool never = values.screen_off == ScreenOff::Never;
    // Without the small waterfall the deck size has no meaning. Its value is kept
    RowValue deck = with_note(values.deck_size, kDeckSizeNotes);
    if (values.waterfall != Waterfall::Small) {
        deck.note = "Needs Waterfall SMALL";
        deck.dead = true;
    }
    const bool waterfall = values.waterfall != Waterfall::Off;
    const int colors = static_cast<int>(values.sound_colors);
    return {{
        {.value = values.brightness},
        {.value = static_cast<int>(values.screen_off), .note = never ? "The screen stays on" : nullptr},
        {.value = values.wake_on_transmit, .note = never ? "Not used while the screen stays on" : nullptr, .dead = never},
        {.reason = values.on_air ? Reason::OnAir : Reason::None},
        with_note(values.second_vfo_shown, kSecondVfoNotes),
        {.value = values.solid_filter},
        with_note(values.antenna_touch, kAntennaKeyNotes),
        with_note(values.key_names_shown, kKeyNamesNotes),
        deck,
        {.value = colors, .note = waterfall ? kColorsNotes[colors] : "Needs Waterfall", .dead = !waterfall},
    }};
}

}  // namespace ui
