// The whole main screen: changing from any state to any other, equal data, short messages, and which action answers
// at points all over the screen, compared with the touch areas of the design.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "main_screen/field_layout.h"
#include "main_screen/layout.h"
#include "main_screen/top_layout.h"
#include "main_screen/turned_line.h"
#include "screen.h"
#include "states.h"

namespace {

using namespace ui;


int failures = 0;
std::vector<lv_area_t> invalidated;
std::string pressed;

void check(bool good, const std::string &step, const std::string &what) {
    if (good) return;
    failures++;
    std::printf("FAILED  %s: %s\n", step.c_str(), what.c_str());
}

const MainScreen::Actions kActions = {
    .function_key = {[](void *, FunctionKey key) { pressed += "word " + std::to_string(int(key)); }, nullptr},
    .bottom_key = {[](void *, BottomKey key) { pressed += "field " + std::to_string(int(key)); }, nullptr},
    .open_filter = {[](void *) { pressed += "filter"; }, nullptr},
    .open_settings = {[](void *) { pressed += "settings"; }, nullptr},
    .open_bands = {[](void *) { pressed += "bands"; }, nullptr},
    .open_macros = {[](void *) { pressed += "macros"; }, nullptr},
    .open_waterfall = {[](void *) { pressed += "waterfall"; }, nullptr},
    .choose = {[](void *, int option) { pressed += "option " + std::to_string(option); }, nullptr},
    .close_strip = {[](void *) { pressed += "CLOSE"; }, nullptr},
    .large_filter = {},
};

// The picture of a state on a screen that never showed anything else
std::vector<uint16_t> fresh_picture(lv_obj_t *next, const char *state) {
    MainScreen fresh;
    lv_screen_load(fresh.create({}));
    show_main_screen(fresh, state);
    sim_refresh_us();
    const auto result = picture();
    lv_screen_load(next);
    return result;
}

void check_changes(MainScreen &shown, lv_obj_t *screen) {
    std::vector<std::vector<uint16_t>> expected;
    for (const char *state : kMainScreenStates) expected.push_back(fresh_picture(screen, state));

    for (size_t from = 0; from < kMainScreenStates.size(); from++) {
        for (size_t to = 0; to < kMainScreenStates.size(); to++) {
            const std::string step = std::string(kMainScreenStates[from]) + " to " + kMainScreenStates[to];
            show_main_screen(shown, kMainScreenStates[from]);
            sim_refresh_us();
            show_main_screen(shown, kMainScreenStates[to]);
            sim_refresh_us();
            check(picture() == expected[to], step, "the picture differs from a new screen");
            if (from != to) continue;
            invalidated.clear();
            show_main_screen(shown, kMainScreenStates[to]);
            check(invalidated.empty(), step, "equal data is drawn again");
        }
    }
}

void check_message(MainScreen &shown) {
    show_main_screen(shown, "Locked");
    sim_refresh_us();
    const auto before = picture();
    sim_reset_stats();
    shown.show_message("ON AIR");
    sim_run(1000);
    std::printf("A message draws %u pixels\n", static_cast<unsigned>(sim_stats.pixels));
    const auto with_message = picture();
    check(before != with_message, "Message", "is not shown");
    shown.show_field(main_screen_state("Locked").field);
    shown.show_message("ON AIR");  // Stays for the full time after the last one
    sim_run(1300);
    check(picture() == with_message, "Message", "goes too early");
    sim_run(200);
    check(picture() == before, "Message", "is still there, or left something");
}

// The number of an option by its name in the design
std::string option_named(const char *state, const char *name) {
    const StripData strip = main_screen_state(state).strip;
    // The design has the older words of the tuner
    if (std::strcmp(name, "OUT") == 0) name = "OFF";
    if (std::strcmp(name, "IN") == 0) name = "ON";
    for (int i = 0; i < StripData::kMaxOptions; i++) {
        const char *label = strip.options[i].label;
        if (label != nullptr && std::strcmp(label, name) == 0) return "option " + std::to_string(i);
    }
    const bool extra = strip.extra.label != nullptr && std::strcmp(strip.extra.label, name) == 0;
    return extra ? "option " + std::to_string(StripData::kExtra) : "unknown option";
}

struct Hit {
    std::string action;
    float x, y, w, h;
    bool contains(float at_x, float at_y, float more) const {
        return at_x > x - more && at_x < x + w + more && at_y > y - more && at_y < y + h + more;
    }
};

std::vector<Hit> hits_of_design(const char *state) {
    const auto file = std::filesystem::path(__FILE__).parent_path().parent_path() / "reference" / (kWide ? "1280x720" : "800x480") /
                      (std::string(state) + ".json");
    std::ifstream in(file);
    std::vector<Hit> hits;
    bool started = false;
    for (std::string line; std::getline(in, line);) {
        started |= line.find("\"hits\"") != std::string::npos;
        char name[40];
        Hit hit;
        if (!started || std::sscanf(line.c_str(), "{\"name\": \"%39[^\"]\", \"x\": %f, \"y\": %f, \"w\": %f, \"h\": %f", name, &hit.x,
                                    &hit.y, &hit.w, &hit.h) != 5) {
            continue;
        }
        // The key in each column of the bottom row. The design has DATA in the second, which is a part of MODE now
        constexpr BottomKey kInColumn[] = {BottomKey::Mode,    BottomKey::Mode,  BottomKey::Band, BottomKey::Agc, BottomKey::Antenna,
                                           BottomKey::Antenna, BottomKey::Split, BottomKey::Rit,  BottomKey::Xit};
        int column = 0;
        while (column < main_layout::kColumns - 1 && hit.x + hit.w / 2 > main_layout::column_x(column + 1)) column++;
        hit.action = name;
        if (hit.y == main_layout::kWordsTouchY) hit.action = "word " + std::to_string(column);
        if (hit.y == main_layout::kBottomTouchY) {
            if (column == 1) continue;
            if (column == 0) hit.w += main_layout::kColumnPitch;
            hit.action = "field " + std::to_string(int(kInColumn[column]));
        }
        if (hit.y > main_layout::kBottomRowY) hit.action = option_named(state, name);
        if (hit.action == "frequency: bands") hit.action = "bands";
        // Beside one large meter the filter is wider than in the design, where the gains stand there, and the block
        // beside it does not answer
        if (hit.action == "filter" && std::strncmp(state, "Large_", 6) == 0) hit.w = top_layout::half::kBesideFilterWidth + 16;
        hits.push_back(hit);
    }
    return hits;
}

// Taps the points of these lines: each touch area answers with its action, and nothing answers beside them
void check_answers(MainScreen &shown, const char *state, const std::vector<Hit> &hits, std::initializer_list<float> lines) {
    constexpr float kEdge = 1;  // An edge may be this far away from the design
    show_main_screen(shown, state);
    size_t answered = 0, points = 0;
    for (const float y : lines) {
        for (float x = 1; x < kWidth; x += 3) {
            pressed.clear();
            sim_touch(true, px(x), px(y));
            sim_run(35);
            sim_touch(false, px(x), px(y));
            sim_run(35);
            points++;
            answered += !pressed.empty();
            bool good = pressed.empty() && std::none_of(hits.begin(), hits.end(), [&](const Hit &h) { return h.contains(x, y, -kEdge); });
            for (const Hit &hit : hits) good |= hit.contains(x, y, kEdge) && pressed == hit.action;
            check(good, state, "wrong action \"" + pressed + "\" at " + std::to_string(int(x)) + "," + std::to_string(int(y)));
        }
    }
    std::printf("%-14s %zu touch areas, %zu of %zu points answer\n", state, hits.size(), answered, points);
    check(!hits.empty() && answered > 0, state, "nothing answers");
}

void check_touch(MainScreen &shown, const char *state) {
    check_answers(shown, state, hits_of_design(state),
                  {1, 30, 52, 57, 94, 99, 120, 138, 143, 149, 154, 200, 270, 275, 300, 340, 363, 369, 400, 440, 445, 470});
}

// The touch areas of the bottom line below the received sound, where it has SPLIT, RIT and XIT too
std::vector<Hit> line_hits(const MainScreenChoices &choices) {
    constexpr float kEnd = kWidth - main_layout::kMargin, kSplit = kEnd - 229, kRit = kSplit + 72, kXit = kRit + 52;
    constexpr float kAntenna = kWide ? 388 : 368;
    const float touch = main_layout::line_top(choices.key_names_shown) - main_layout::kLineTouchBefore;
    // Where each begins and how wide it answers
    struct Word {
        BottomKey key;
        float x, width;
    };
    const Word words[] = {
        {BottomKey::Mode, 8, 108},           {BottomKey::Band, 116, 102},
        {BottomKey::Agc, 218, kAntenna - 226}, {BottomKey::Split, kSplit - 9, 72}, {BottomKey::Rit, kRit - 9, 52},
        {BottomKey::Xit, kXit - 9, 52},      {BottomKey::Antenna, kAntenna - 8, kSplit - 1 - kAntenna}};
    std::vector<Hit> hits;
    for (const Word &word : words) {
        if (word.key == BottomKey::Antenna && choices.antenna_touch != AntennaTouch::TouchKey) continue;
        const std::string name = "field " + std::to_string(int(word.key));
        hits.push_back({name, word.x, touch, word.width, main_layout::kLineTouchHeight});
    }
    return hits;
}

// The field with one row of frequencies, which the design does not have. The main frequency answers in its row, from the
// function words to its square. Nothing answers on the second frequency or where the sound is. Below the sound the line
// of the slim deck or the columns of the tall one answer
void check_row_touch(MainScreen &shown) {
    constexpr float kMarkEnd = main_layout::kMargin + frequency_width(DigitFont::Second) + 9 + 36;
    constexpr float kTop = main_layout::kWordsTouchY + main_layout::kWordsTouchHeight;
    const auto bands = [](float bottom) {
        return Hit{"bands", main_layout::kMargin, kTop, kMarkEnd - main_layout::kMargin, bottom - kTop};
    };
    const auto word = [](BottomKey key, float x, float width) {
        return Hit{"field " + std::to_string(int(key)), x, 228, width, main_layout::kWordsTouchHeight};
    };
    const auto lines = {182.0f, 225.0f, 232.0f, 246.0f, 252.0f, 265.0f, 279.0f, 285.0f, 300.0f, 340.0f};
    check_answers(shown, "Waterfall_Names_held_SSB_receive",
                  {bands(228), word(BottomKey::Split, 6, 124), word(BottomKey::Rit, 132, 52), word(BottomKey::Xit, 184, 52)},
                  lines);

    const auto down = {182.0f, 225.0f, 246.0f, 252.0f, 300.0f, 362.0f, 376.0f, 386.0f, 390.0f, 400.0f,
                       424.0f, 428.0f, 434.0f, 440.0f, 447.0f, 470.0f, 476.0f};
    for (const char *state :
         {"Waterfall_SSB_receive", "Waterfall_Names_off_SSB_receive", "Waterfall_Antenna_key_SSB_receive"}) {
        std::vector<Hit> hits = line_hits(choices_of(state));
        hits.push_back(bands(249));
        check_answers(shown, state, hits, down);
    }
    std::vector<Hit> tall = hits_of_design("SSB_receive");
    std::erase_if(tall, [](const Hit &hit) { return hit.y < main_layout::kBottomRowY - 8; });
    tall.push_back(bands(249));
    check_answers(shown, "Waterfall_tall_SSB_receive", tall, down);
}

// Which settings stand below the frequencies with each choice: the line or the columns, told by what answers above the
// line. A hold on the received sound answers right above the line, so it reaches down to it
void check_decks(MainScreen &shown) {
    constexpr KeyNamesShown kNames[] = {KeyNamesShown::Off, KeyNamesShown::Press, KeyNamesShown::PressAndHold,
                                        KeyNamesShown::TouchKey};
    const auto touch = [](float y, uint32_t ms) {
        pressed.clear();
        sim_touch(true, px(30), px(y));
        sim_run(ms);
        sim_touch(false, px(30), px(y));
        sim_run(35);
        return pressed;
    };
    for (const KeyNamesShown names : kNames) {
        for (const Waterfall waterfall : {Waterfall::Off, Waterfall::Small, Waterfall::Large}) {
            for (const DeckSize deck : {DeckSize::Slim, DeckSize::Tall}) {
                const bool held = names == KeyNamesShown::PressAndHold;
                const bool line = held || waterfall == Waterfall::Large ||
                                  (waterfall == Waterfall::Small && deck == DeckSize::Slim);
                const std::string what = "names " + std::to_string(int(names)) + ", waterfall " +
                                         std::to_string(int(waterfall)) + ", deck " + std::to_string(int(deck));
                MainScreenState state = main_screen_state("SSB_receive");
                state.key_names_shown = names;
                state.waterfall = waterfall;
                state.deck_size = deck;
                show_main_screen(shown, state);
                const std::string mode = "field " + std::to_string(int(BottomKey::Mode));
                // Above the line but in the columns, which are higher
                if (!held) {
                    const float y = names == KeyNamesShown::Press ? main_layout::kBottomRowY + 8
                                                                  : main_layout::kLowBottomRowY + 10;
                    check((touch(y, 35) == mode) != line, "Decks", what + (line ? ": columns" : ": a line"));
                }
                const float above = main_layout::line_top(names) - 20;
                check((touch(above, 700) == "waterfall") == (line && waterfall != Waterfall::Off), "Decks",
                      what + ": the sound above the line, \"" + pressed + "\"");
            }
        }
    }
}

// The design has no frequency at the top and no line below the sound: its touch areas above the bottom of the screen,
// with the frequency, the sound and the line in their places. The sound opens the filter choice, as FILTER does, which
// the second frequency can hide
void check_top(MainScreen &shown, const std::string &name, bool filter_shown) {
    const std::string state = "Waterfall_top_" + name;
    const MainScreenChoices choices = choices_of(state.c_str());
    const bool large = choices.meters_at_top == MetersAtTop::OneLarge;
    const std::string design = std::string(large ? "Large_" : "") + without_choices(state.c_str());
    std::vector<Hit> hits = hits_of_design(design.c_str());
    std::erase_if(hits, [&](const Hit &hit) {
        return hit.action == "bands" || (!filter_shown && hit.action == "filter") || hit.y >= main_layout::kBottomRowY - 8;
    });
    for (Hit &hit : hits) {
        if (large && hit.action == "filter") hit.w = top_layout::half::kRowFilterWidth + 16;
    }
    const Rect bands = field_layout(choices.key_names_shown, Waterfall::Large, choices.meters_at_top, 0).touch;
    const Rect sound = main_layout::sound_area(choices.key_names_shown, Waterfall::Large).area;
    const float touch = main_layout::line_top(choices.key_names_shown) - main_layout::kLineTouchBefore;
    hits.push_back({"bands", bands.x, bands.y, bands.w, bands.h});
    hits.push_back({"filter", sound.x, sound.y, sound.w, touch - sound.y});
    for (const Hit &hit : line_hits(choices)) hits.push_back(hit);
    const auto lines = {1.0f,   30.0f,  47.0f,  57.0f,  62.0f,  70.0f,  100.0f, 120.0f, 128.0f, 150.0f, 170.0f, 174.0f,
                        180.0f, 205.0f, 214.0f, 228.0f, 240.0f, 280.0f, 340.0f, 358.0f, 362.0f, 386.0f, 390.0f, 409.0f,
                        416.0f, 424.0f, 428.0f, 434.0f, 440.0f, 447.0f, 470.0f, 476.0f};
    check_answers(shown, state.c_str(), hits, lines);
}

void check_top_touch(MainScreen &shown) {
    for (const char *meters : {"", "Large_"}) {
        const std::string before = meters;
        check_top(shown, before + "SSB_receive", true);
        check_top(shown, before + "Names_held_SSB_receive", true);
        check_top(shown, before + "Names_off_SSB_receive", true);
        check_top(shown, before + "Antenna_key_SSB_receive", true);
        check_top(shown, before + "Antenna_key_Names_off_SSB_receive", true);
        // One large meter has room for both
        check_top(shown, before + "Split_pile_up", !before.empty());
    }
    // Nothing of it answers behind a strip or without the link
    for (const char *name : {"Choose_mode", "Link_lost", "Radio_off", "Large_Choose_tuner", "Large_Link_lost"}) {
        const std::string state = std::string("Waterfall_top_") + name;
        check_answers(shown, state.c_str(), hits_of_design(name), {30, 70, 100, 150, 200, 280, 340, 400, 440});
    }
}

// Every message fits in each place the frequency at the top leaves for one
void check_messages_fit() {
    for (const MetersAtTop meters : {MetersAtTop::Three, MetersAtTop::OneLarge}) {
        const FieldLayout layout = field_layout(KeyNamesShown::Press, Waterfall::Large, meters, 0);
        const float width = std::min(layout.message.width, layout.transmit_message.width);
        for (const char *message :
             {"LOCKED", "ON AIR", "TX UNKNOWN", "NO ARCI", "REMOTE LOST", "NOT AVAILABLE", "NOT SWITCHED", "NO ANSWER",
              "NOT IN FM", "NOT IN AM", "NOT IN CW", "NOTHING HEARD", "NAME NOT FOUND", "WRONG PASSWORD", "REJECTED",
              "RADIO UNIT HUNG UP", "NO NETWORK", "OUT OF RANGE"}) {
            const TextSize sizes[] = {TextSize::k20, TextSize::k18, TextSize::k16};
            const Letters letters = fitting_letters(message, width, sizes);
            check(text_width(message, letters.size, letters.weight) <= width, "Messages at the top", message);
        }
    }
}

// The name of a turned value, or its short one, and the widest value stand beside each other in each place at the top
void check_values_fit() {
    using short_track::kWidestLevel, short_track::kWidestOffset;
    struct Value {
        const char *short_label, *widest;
        const char *track_room = nullptr;  // With a track: what its right end is kept free for
    };
    constexpr Value kValues[] = {
        {"PWR", "100 W", kWidestLevel},  {"MON", "20", kWidestLevel},    {"CARR", "100%", kWidestLevel},
        {"SPEED", "60 WPM", kWidestLevel}, {"NR1", "10", kWidestLevel},    {"NR2", "20 ms", kWidestLevel},
        {"NB", "10", kWidestLevel},      {"IN", "100", kWidestLevel},    {"OUT", "100", kWidestLevel},
        {"AF", "MUTED", kWidestLevel},   {"RF", "100", kWidestLevel},    {"OFFSET", "\xE2\x88\x92" "9999 Hz", kWidestOffset},
        {"DATA", "OFF"},                 {"LO CUT", "9999 Hz"},          {"HI CUT", "9999 Hz"},
        {"WIDTH", "9999 Hz"},            {"SHIFT", "9999 Hz"},           {"NOTCH", "9999 Hz"},
    };
    using namespace top_layout;
    constexpr float kSpace = 10, kLeastTrack = 50;
    constexpr float kBesideThree = kWide ? kFilterWidth : kRightX - 8 - kFilterX, kEndOfRow = kRightEdge - half::kRowPartX;
    constexpr float kWholeRow = kRightEdge - half::kRightX;
    for (const Value &value : kValues) {
        const float label = short_track::whole_width(value.short_label, TextSize::k20);
        const float plain = label + kSpace + short_track::whole_width(value.widest, TextSize::k28);
        check(plain <= kBesideThree && plain <= half::kPairWidth, "Values at the top", value.short_label);
        if (value.track_room == nullptr) {
            check(plain <= kEndOfRow, "Values at the end of the row", value.short_label);
            continue;
        }
        const float kept = short_track::whole_width(value.track_room, TextSize::k28);
        check(label + kept + 2 * short_track::kGap + kLeastTrack <= kWholeRow, "Values with a track", value.short_label);
    }
}

}  // namespace

int main() {
    lv_display_t *display = start_display();
    lv_display_add_event_cb(
        display, [](lv_event_t *event) { invalidated.push_back(*static_cast<lv_area_t *>(lv_event_get_param(event))); },
        LV_EVENT_INVALIDATE_AREA, nullptr);
    {
        MainScreen shown;
        lv_obj_t *screen = shown.create(kActions);
        lv_screen_load(screen);
        check_changes(shown, screen);
        check_message(shown);
        for (const char *state : {"SSB_receive", "SSB_transmit", "CW_with_RIT", "FT8_receive", "Everything_on", "Memory_channel",
                                  "Refused_on_air", "Choose_tuner", "Choose_tuner_refused_when_locked", "Choose_mode", "Choose_mode_in_CW",
                                  "Choose_mode_with_some_not_available", "Choose_AGC", "Choose_NR", "Choose_NB", "Choose_band",
                                  "Type_a_frequency", "Link_lost", "Remote_lost", "Radio_off",
                                  "Large_SSB_receive", "Large_Turn_AF_gain", "Large_SSB_transmit", "Large_Choose_tuner",
                                  "Large_Link_lost", "Large_Remote_lost", "Large_Radio_off", "Antenna_key_SSB_receive", "Antenna_key_Choose_antenna",
                                  "Antenna_key_Choose_ANT_1_or_2", "Antenna_key_Link_lost"}) {
            check_touch(shown, state);
        }
        check_row_touch(shown);
        check_decks(shown);
        check_top_touch(shown);
        check_messages_fit();
        check_values_fit();
        lv_screen_load(create_screen());
    }
    std::printf(failures == 0 ? "all good\n" : "%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
