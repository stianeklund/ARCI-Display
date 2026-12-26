// What the function words, the bottom row and the names of F1 to F6 draw again after a change, and which action each
// touch area calls.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "main_screen/bottom_row.h"
#include "main_screen/function_row.h"
#include "main_screen/key_names.h"
#include "main_screen/layout.h"
#include "screen.h"

namespace {

using ui::BottomKey;
using ui::FunctionKey;
using ui::LampState;
using ui::RadioState;
using ui::Rect;
using namespace ui::main_layout;

constexpr uint32_t kMostAreas = 10;

int failures = 0;
std::vector<lv_area_t> invalidated;
std::string pressed;

void check(bool good, const std::string &step, const char *what) {
    if (good) return;
    failures++;
    std::printf("FAILED  %s: %s\n", step.c_str(), what);
}

struct Data {
    ui::FunctionRowValues functions;
    ui::BottomValues bottom;
    ui::KeyNamesValues names;

    void radio(RadioState state) { functions.radio = bottom.radio = names.radio = state; }
};

struct Rows {
    lv_obj_t *screen = ui::create_screen();
    ui::FunctionRow functions;
    ui::BottomRow bottom;
    ui::KeyNames names;

    Rows() {
        ui::create_panel(screen, {0, 0, ui::kWidth, kTopPanelHeight}, ui::color::kPanel);
        functions.create(screen, {[](void *context, FunctionKey key) {
                                      static_cast<std::string *>(context)->append("word " + std::to_string(int(key)) + ";");
                                  },
                                  &pressed});
        bottom.create(screen, true, {[](void *context, BottomKey key) {
                                         static_cast<std::string *>(context)->append("field " + std::to_string(int(key)) + ";");
                                     },
                                     &pressed});
        names.create(screen, ui::KeyNamesShown::Press);
    }
    ~Rows() { lv_obj_delete(screen); }

    void show(const Data &data) {
        functions.show(data.functions);
        bottom.show(data.bottom);
        names.show(data.names);
    }
};

Data receiving() {
    Data data;
    data.functions[FunctionKey::Tuner].state = LampState::On;
    data.functions[FunctionKey::Preamp].state = LampState::On;
    data.functions[FunctionKey::NoiseReduction] = {LampState::On, "NR1"};
    data.functions[FunctionKey::NoiseBlanker] = {LampState::On, "NB1"};
    data.bottom = {.mode = "USB", .band = "20 m", .agc = "SLOW", .antenna = "Triband", .data_available = true,
                   .data = false, .shifts = {.split = false, .rit = false, .xit = false}};
    data.names.pressed = {"20M FT8", "10M FT8", "30M CW", "CQ CALL", "TNX 73", nullptr};
    data.radio(RadioState::Receive);
    return data;
}

Rect word_column(FunctionKey key) { return {column_x(int(key)), kTopPanelHeight - 41, kColumnPitch, 41}; }
Rect field_column(int column, int columns = 1) { return {column_x(column), kBottomRowY, columns * kColumnPitch, 74}; }
Rect name_cell(int key) {
    const float width = ui::kWidth * 148 / 905;
    return {ui::kWidth * (88 + 148 * key) / 905 - width / 2, kKeyNamesY + 1, width, 37};
}
const Rect kEverything = {0, 0, ui::kWidth, ui::kHeight};

// Shows the data, checks that only the given places are drawn again, and that the result is the same as new rows
void step(Rows &rows, const std::string &name, const Data &data, const std::vector<Rect> &places) {
    invalidated.clear();
    sim_reset_stats();
    rows.show(data);
    const std::vector<lv_area_t> changed = invalidated;
    sim_refresh_us();
    std::printf("%-44s %6llu pixels %2u areas %3u draw tasks\n", name.c_str(), static_cast<unsigned long long>(sim_stats.pixels),
                static_cast<unsigned>(sim_stats.areas), static_cast<unsigned>(sim_stats.tasks));
    check(places.empty() == changed.empty(), name, places.empty() ? "something is drawn again" : "nothing is drawn again");
    check(sim_stats.areas <= kMostAreas, name, "too many areas");
    for (const lv_area_t &area : changed) {
        bool allowed = false;
        for (const Rect &place : places) {
            const lv_area_t inside = ui::to_px(place);
            allowed |= area.x1 >= inside.x1 && area.x2 <= inside.x2 && area.y1 >= inside.y1 && area.y2 <= inside.y2;
        }
        check(allowed, name, "a neighbour is drawn again");
    }

    const auto updated = picture();
    {
        Rows fresh;
        fresh.show(data);
        lv_screen_load(fresh.screen);
        sim_refresh_us();
        check(updated == picture(), name, "the picture differs from rows that are made new");
        lv_screen_load(rows.screen);
        sim_refresh_us();
    }

    invalidated.clear();
    rows.show(data);
    check(invalidated.empty(), name, "the same data is drawn again");
}

void check_updates(Rows &rows) {
    const Data start = receiving();
    step(rows, "Everything, first time", start, {kEverything});
    step(rows, "The same data", start, {});

    static constexpr const char *kWords[] = {"VOX", "XVTR", "AT", "PROC", "PRE", "ATT", "NOTCH", "NR", "NB"};
    for (int i = 0; i < kColumns; i++) {
        const auto key = static_cast<FunctionKey>(i);
        Data data = start;
        LampState &state = data.functions[key].state;
        state = state == LampState::On ? LampState::Off : LampState::On;
        step(rows, std::string(kWords[i]) + (state == LampState::On ? " on" : " off"), data, {word_column(key)});
        step(rows, std::string(kWords[i]) + " back", start, {word_column(key)});
    }

    Data data = start;
    data.functions[FunctionKey::Notch] = {LampState::On, "A.NOTCH"};
    step(rows, "Notch AUTO: smaller word, triangle moves", data, {word_column(FunctionKey::Notch)});
    data.functions[FunctionKey::Tuner].state = LampState::Busy;
    step(rows, "Tuning", data, {word_column(FunctionKey::Tuner)});
    data.functions.strip_open = true;
    step(rows, "A strip opens: no triangles", data,
         {word_column(FunctionKey::Tuner), word_column(FunctionKey::Notch), word_column(FunctionKey::NoiseReduction),
          word_column(FunctionKey::NoiseBlanker)});
    step(rows, "Back to the start", start, {kEverything});

    data = start;
    data.bottom.shifts.split.reset();
    data.bottom.shifts.xit.reset();
    step(rows, "SPLIT and XIT are not known", data, {field_column(6), field_column(8)});
    data.bottom.shifts.split = false;
    step(rows, "SPLIT is known", data, {field_column(6)});
    step(rows, "XIT is known", start, {field_column(8)});

    data = start;
    data.bottom.shifts.offset = "+0.12";
    step(rows, "Offset changes while RIT and XIT are off", data, {});
    data.bottom.shifts.rit = true;
    step(rows, "RIT on", data, {field_column(7)});
    const Rect rit = field_column(7);
    for (const char *offset : {"+0.13", "0", "\u22120.01", "\u22129.99"}) {
        data.bottom.shifts.offset = offset;
        step(rows, std::string("RIT ") + offset, data, {{rit.x, rit.y + 6, rit.w, rit.h - 6}});
    }
    data.bottom.shifts.split = true;
    data.bottom.shifts.split_offset = "\u221235.9M";
    // The widest value reaches half a unit into the space beside its column
    step(rows, "Split, widest value", data, {{field_column(6).x - 2, kBottomRowY, kColumnPitch + 4, 74}});
    data.bottom.data = true;
    step(rows, "DATA on", data, {field_column(1)});
    data.bottom.data = false;
    data.bottom.mode = "FSK-R";
    data.bottom.data_available = false;
    data.functions[FunctionKey::Proc].state = LampState::Blocked;
    step(rows, "Mode to FSK-R", data, {field_column(0), field_column(1), word_column(FunctionKey::Proc)});
    data.bottom.mode = "FM";
    data.bottom.agc_available = false;
    data.functions[FunctionKey::Notch].state = LampState::Blocked;
    step(rows, "Mode to FM", data, {field_column(0), field_column(3), word_column(FunctionKey::Notch)});
    data.bottom.agc_available = true;
    data.functions[FunctionKey::Notch].state = LampState::Off;
    step(rows, "FM and back", data, {field_column(3), word_column(FunctionKey::Notch)});
    data.bottom.mode = "CW";
    data.functions[FunctionKey::Vox].text = "BK-IN";
    data.functions[FunctionKey::Proc] = {LampState::Off, "CARR"};
    step(rows, "Mode to CW", data, {field_column(0), word_column(FunctionKey::Vox), word_column(FunctionKey::Proc)});
    data.radio(RadioState::Transmit);
    for (const FunctionKey key : {FunctionKey::Preamp, FunctionKey::NoiseReduction, FunctionKey::NoiseBlanker}) {
        data.functions[key].state = LampState::OnWithoutEffect;
    }
    step(rows, "Transmit", data,
         {field_column(0), field_column(2), field_column(3), word_column(FunctionKey::Preamp),
          word_column(FunctionKey::NoiseReduction), word_column(FunctionKey::NoiseBlanker)});
    data.radio(RadioState::Receive);
    data.functions = start.functions;
    step(rows, "Receive, words back to the start", data, {kEverything});
    data = start;
    step(rows, "Bottom row back to the start", data, {kEverything});

    for (const char *antenna : {"2 Fan Dipole", "\u00C5s\u00E5ne \u00D8vre \u00E6\u00F8\u00E5\u00FF", "WWWWWWWWWWWWWWWW", "",
                                "\u00C5\u00C5\u00C5\u00C5\u00C5\u00C5\u00C5\u00C5\u00C5\u00C5\u00C5\u00C5\u00C5\u00C5\u00C5\u00C5",
                                "iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii"}) {
        data.bottom.antenna = antenna;
        step(rows, "Antenna", data, {field_column(4, 2)});
    }
    data = start;
    data.bottom.antenna_touch = ui::AntennaTouch::TouchKey;
    const Rect antenna = {column_x(4), kBottomTouchY, 2 * kColumnPitch, kKeyNamesY - kBottomTouchY};
    step(rows, "The antenna becomes a touch key", data, {antenna});
    data.bottom.antenna = "\u00C5s\u00E5ne \u00D8vre \u00E6\u00F8\u00E5 WWWWWWWWWW";
    step(rows, "Another antenna on the touch key", data, {field_column(4, 2)});
    data = start;
    step(rows, "The antenna is only shown again", data, {antenna});
    data.names.pressed[2] = "CQ CONTEST WWWWW";
    step(rows, "Long name of F3", data, {field_column(4, 2), name_cell(2)});
    data.names.pressed[0] = "";
    step(rows, "F1 without a macro", data, {name_cell(0)});

    data.radio(RadioState::NoLink);
    step(rows, "Link lost", data, {kEverything});
    data.radio(RadioState::Off);
    step(rows, "Radio off", data, {kEverything});
    step(rows, "Radio on", start, {kEverything});
}

struct Touch {
    std::string name;
    float x, y;  // The middle, in logical units
};

// The touch areas of the design that belong to these rows
std::vector<Touch> touches_of_design() {
    const auto file = std::filesystem::path(__FILE__).parent_path().parent_path() / "reference" /
                      (ui::kWide ? "1280x720" : "800x480") / "SSB_receive.json";
    std::ifstream in(file);
    std::vector<Touch> touches;
    bool hits = false;
    for (std::string line; std::getline(in, line);) {
        hits |= line.find("\"hits\"") != std::string::npos;
        char name[40];
        float x, y, w, h;
        if (hits && std::sscanf(line.c_str(), "{\"name\": \"%39[^\"]\", \"x\": %f, \"y\": %f, \"w\": %f, \"h\": %f", name, &x, &y, &w,
                                &h) == 5 &&
            (y == 97 || y == 366)) {
            if (y == 97) y = kWordsTouchY;  // It moves with the height of the panel
            touches.push_back({name, x + w / 2, y + h / 2});
        }
    }
    return touches;
}

std::string tap(const Touch &touch) {
    pressed.clear();
    sim_touch(true, ui::px(touch.x), ui::px(touch.y));
    sim_run(60);
    const std::string on_press = pressed;
    sim_run(1500);
    sim_touch(false, ui::px(touch.x), ui::px(touch.y));
    sim_run(60);
    check(pressed == on_press, touch.name, "more happens after the press");
    return on_press;
}

void check_touch(Rows &rows) {
    static constexpr struct {
        const char *name, *action;
    } kExpected[] = {{"VOX", "word 0;"},   {"XVTR", "word 1;"},  {"AT", "word 2;"},    {"PROC", "word 3;"},
                     {"PRE", "word 4;"},   {"ATT", "word 5;"},   {"NOTCH", "word 6;"}, {"NR1", "word 7;"},
                     {"NB1", "word 8;"},   {"MODE", "field 0;"}, {"DATA", "field 1;"}, {"BAND", "field 2;"},
                     {"AGC", "field 3;"},  {"SPLIT", "field 4;"}, {"RIT", "field 5;"},  {"XIT", "field 6;"}};
    const std::vector<Touch> touches = touches_of_design();
    check(touches.size() == std::size(kExpected), "Touch", "the design has another number of touch areas");

    Data data = receiving();
    rows.show(data);
    int right = 0;
    for (const Touch &touch : touches) {
        const std::string action = tap(touch);
        bool good = false;
        for (const auto &expected : kExpected) good |= touch.name == expected.name && action == expected.action;
        check(good, touch.name, ("wrong action: \"" + action + "\"").c_str());
        right += good;
    }
    std::printf("%d of %zu touch areas give their action\n", right, touches.size());

    const auto expect = [&](const char *when, const Data &shown, auto &&answers) {
        rows.show(shown);
        for (const Touch &touch : touches) {
            const bool answered = !tap(touch).empty();
            check(answered == answers(touch), std::string(when) + ", " + touch.name, answered ? "answers" : "does not answer");
        }
    };
    data.radio(RadioState::Transmit);
    expect("Transmit", data, [](const Touch &) { return true; });  // The caller says no
    data.functions[FunctionKey::Proc].state = LampState::Blocked;
    data.bottom.data_available = false;
    expect("PROC and DATA cannot be used", data, [](const Touch &t) { return t.name != "PROC" && t.name != "DATA"; });
    data = receiving();
    data.functions.strip_open = true;
    expect("A strip is open", data, [](const Touch &t) { return t.y > kBottomRowY; });
    data = receiving();
    data.radio(RadioState::NoLink);
    expect("Link lost", data, [](const Touch &) { return false; });
    data = receiving();
    data.radio(RadioState::Off);
    expect("Radio off", data, [](const Touch &) { return false; });

    data = receiving();
    rows.show(data);
    const Touch antenna = {"ANTENNA", column_x(5), 404};
    check(tap(antenna).empty(), "ANT", "answers although it is only shown");
    data.bottom.antenna_touch = ui::AntennaTouch::TouchKey;
    rows.show(data);
    check(tap(antenna) == "field 7;", "ANTENNA", "does not answer");
    rows.show(receiving());
    check(tap({"F1", 80, 465}).empty(), "F1", "answers");
}

}  // namespace

int main() {
    lv_display_t *display = start_display();
    lv_display_add_event_cb(
        display, [](lv_event_t *event) { invalidated.push_back(*static_cast<lv_area_t *>(lv_event_get_param(event))); },
        LV_EVENT_INVALIDATE_AREA, nullptr);
    {
        Rows rows;
        lv_screen_load(rows.screen);
        check_updates(rows);
        check_touch(rows);
        lv_screen_load(ui::create_screen());
    }
    std::printf(failures == 0 ? "all good\n" : "%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
