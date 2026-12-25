// Touches the settings pages like a finger does, and checks what is reported, when, and how much is redrawn.
#include <malloc.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "settings/layout.h"
#include "settings/section_display.h"
#include "settings/setting_rows.h"
#include "settings/settings_frame.h"
#include "settings_sections.h"
#include "screen.h"

using namespace ui;

static int failures = 0;

#define CHECK(condition, ...)                          \
    do {                                               \
        if (!(condition)) {                            \
            failures++;                                \
            std::printf("FAILED line %d: ", __LINE__); \
            std::printf(__VA_ARGS__);                  \
            std::printf("\n");                         \
        }                                              \
    } while (0)

static constexpr uint32_t kReadMs = 40;  // Longer than the time between two readings of the touch panel
static constexpr float kPixel = 1 / kScale;
static constexpr float kRight = kWidth - 16, kUnit = kWide ? 120 : 116;
static constexpr float kArrowWidth = (2 * kUnit + 4) * 0.26f;

struct Report {
    int row, value;
    uint32_t time;
};

// Stands in for the logic that owns the settings
struct Owner {
    lv_obj_t *screen = nullptr;
    SettingsFrame frame;
    SettingRows rows;
    Section section = Section::Display;
    DisplayValues display;
    AudioValues audio;
    CwValues cw;
    MeterValues meters;
    std::vector<Report> reports;
    std::vector<Section> opened;
    int closed = 0;

    void show_rows(std::span<const RowValue> values) {
        rows.show(values);
        frame.show_message(message_for(values));
    }

    void show() {
        switch (section) {
            case Section::MainScreen: show_rows(main_screen_rows({})); break;
            case Section::Meters: show_rows(meter_rows(meters)); break;
            case Section::Display: show_rows(display_rows(display)); break;
            case Section::Cw: show_rows(cw_rows(cw)); break;
            case Section::Audio: show_rows(audio_rows(audio)); break;
            case Section::Cat: show_rows(cat_rows({})); break;
            case Section::Antennas:
            case Section::Macros: show_rows({}); break;
        }
    }

    void open(Section next) {
        section = next;
        std::span<const RowSpec> specs;
        if (next == Section::MainScreen) specs = main_screen_specs();
        if (next == Section::Meters) specs = meter_specs();
        if (next == Section::Display) specs = display_specs();
        if (next == Section::Cw) specs = cw_specs();
        if (next == Section::Audio) specs = audio_specs();
        if (next == Section::Cat) specs = cat_specs();
        rows.open(screen, specs, {on_row, this});
        frame.show_section(next);
        show();
    }

    static void on_row(void *context, int row, int value) {
        Owner &owner = *static_cast<Owner *>(context);
        owner.reports.push_back({row, value, lv_tick_get()});
        if (owner.section == Section::Display) {
            if (row == 0) owner.display.brightness = value;
            if (row == 1) owner.display.screen_off = static_cast<ScreenOff>(value);
            if (row == 2) owner.display.wake_on_transmit = value != 0;
            if (row == 3 && owner.display.on_air) {
                owner.frame.show_message({"ON AIR", MessageKind::Toast});
                return;
            }
        }
        if (owner.section == Section::Audio) owner.audio.levels[row] = value;
        owner.show();
    }

    static void on_open(void *context, Section section) {
        Owner &owner = *static_cast<Owner *>(context);
        owner.opened.push_back(section);
        owner.open(section);
    }

    static void on_close(void *context) { static_cast<Owner *>(context)->closed++; }
};

static Owner owner;

static void finger(bool down, float x, float y) {
    sim_touch(down, static_cast<int>(std::floor(x * kScale)), static_cast<int>(std::floor(y * kScale)));
    sim_run(kReadMs);
}

static void tap(float x, float y) {
    finger(true, x, y);
    finger(false, x, y);
}

static size_t heap_used() {
    size_t used = 0;
    _HEAPINFO entry = {};
    while (_heapwalk(&entry) == _HEAPOK) used += entry._useflag == _USEDENTRY ? entry._size : 0;
    return used;
}

static int object_count() {
    int count = 0;
    lv_obj_tree_walk(owner.screen, [](lv_obj_t *, void *n) { ++*static_cast<int *>(n); return LV_OBJ_TREE_WALK_NEXT; }, &count);
    return count;
}

struct Target {
    const char *name;
    Rect area;
    int row, value;  // What a press must report
};

// Every key in the middle and on the last pixel of each edge, and just outside, where it must stay silent
template <typename Reset>
static void check_targets(std::span<const Target> targets, Reset reset) {
    for (const Target &target : targets) {
        const Rect &a = target.area;
        const lv_area_t p = to_px(a);
        const float left = (p.x1 + 0.5f) / kScale, right = (p.x2 + 0.5f) / kScale;
        const float top = (p.y1 + 0.5f) / kScale, bottom = (p.y2 + 0.5f) / kScale;
        const float x = a.x + a.w / 2, y = a.y + a.h / 2;
        const Point inside[] = {{x, y}, {left, y}, {right, y}, {x, top}, {x, bottom}, {left, top}, {right, bottom}};
        for (const Point &at : inside) {
            reset();
            owner.reports.clear();
            finger(true, at.x, at.y);
            const bool right_report = owner.reports.size() == 1 && owner.reports[0].row == target.row &&
                                      owner.reports[0].value == target.value;
            CHECK(right_report, "%s at %.1f,%.1f: %zu reports", target.name, at.x, at.y, owner.reports.size());
            finger(false, at.x, at.y);
            CHECK(owner.reports.size() == 1, "%s reports again when released", target.name);
        }
        const Point outside[] = {{left - kPixel, y}, {right + kPixel, y}, {x, top - kPixel}, {x, bottom + kPixel}};
        for (const Point &at : outside) {
            reset();
            owner.reports.clear();
            tap(at.x, at.y);
            CHECK(owner.reports.empty(), "%s answers outside its area at %.1f,%.1f", target.name, at.x, at.y);
        }
    }
}

static void check_display_keys() {
    const float two = kRight - 2 * kUnit - 4;
    const Target targets[] = {
        {"screen off <", {two, 168, kArrowWidth, 56}, 1, 1},
        {"screen off >", {kRight - kArrowWidth, 168, kArrowWidth, 56}, 1, 3},
        {"wake OFF", {two, 264, kUnit, 56}, 2, 0},
        {"wake ON", {kRight - kUnit, 264, kUnit, 56}, 2, 1},
        {"restart", {two, 360, 2 * kUnit + 4, 56}, 3, 0},
    };
    owner.open(Section::Display);
    for (const Target &target : targets) {
        check_targets({&target, 1}, [&] {
            owner.display = {.brightness = 78, .wake_on_transmit = target.value == 0};
            owner.show();
        });
    }
    // The option that is already chosen, and the end of the list
    owner.display = {.screen_off = ScreenOff::After5};
    owner.show();
    owner.reports.clear();
    tap(kRight - kUnit / 2, 292);
    tap(two + 20, 196);
    CHECK(owner.reports.empty(), "keys that change nothing reported %zu times", owner.reports.size());
}

static void check_audio_keys() {
    std::vector<Target> targets;
    for (int row = 0; row < 5; row++) {
        const float y = 66 + 84.0f * row, start = row == 4 ? 2 : 5;
        targets.push_back({"minus", {kRight - 2 * kUnit - 4, y, kArrowWidth, 56}, row, static_cast<int>(start) - 1});
        targets.push_back({"plus", {kRight - kArrowWidth, y, kArrowWidth, 56}, row, static_cast<int>(start) + 1});
    }
    owner.open(Section::Audio);
    check_targets(targets, [] {
        owner.audio = {};
        owner.show();
    });
}

static void check_repeat() {
    const float plus = kRight - 20, minus = kRight - 2 * kUnit + 16, y = 94;
    owner.open(Section::Audio);
    owner.audio = {};
    owner.audio.levels[0] = 0;
    owner.show();
    owner.reports.clear();
    finger(true, plus, y);
    CHECK(owner.reports.size() == 1, "plus must act at once");
    sim_run(500);
    finger(true, plus - 300, y + 200);  // Sliding off does not stop it, as in the design
    sim_run(2000);
    CHECK(owner.reports.size() == 9 && owner.audio.levels[0] == 9, "held to the end: %zu reports, value %d",
          owner.reports.size(), owner.audio.levels[0]);
    std::printf("hold +: reports after");
    for (size_t i = 1; i < owner.reports.size(); i++) {
        const uint32_t after = owner.reports[i].time - owner.reports[0].time, wanted = 450 + 90 * (i - 1);
        std::printf(" %u", after);
        CHECK(after >= wanted && after <= wanted + 2 * i, "repeat %zu came after %u ms, not %u", i, after, wanted);
    }
    std::printf(" ms\n");
    finger(false, plus, y);
    tap(minus, y);
    CHECK(owner.audio.levels[0] == 8, "minus after the end was reached: %d", owner.audio.levels[0]);

    owner.reports.clear();
    finger(true, minus, y);
    finger(false, minus, y);
    sim_run(1000);
    CHECK(owner.reports.size() == 1, "a short tap reported %zu times", owner.reports.size());

    owner.reports.clear();  // Two quick taps, the second one held: the wait must start again
    tap(minus, y);
    finger(true, minus, y);
    sim_run(400 - kReadMs);
    CHECK(owner.reports.size() == 2, "two quick taps reported %zu times", owner.reports.size());
    sim_run(100);
    CHECK(owner.reports.size() == 3, "the second tap was held, %zu reports", owner.reports.size());
    finger(false, minus, y);

    owner.open(Section::Display);  // Arrow keys do not repeat in the design
    owner.display = {.screen_off = ScreenOff::After5};
    owner.show();
    owner.reports.clear();
    finger(true, plus, 196);
    sim_run(1500);
    finger(false, plus, 196);
    CHECK(owner.reports.size() == 1, "an arrow key repeated: %zu reports", owner.reports.size());

    owner.open(Section::Audio);  // Opening another section while a key is held
    owner.audio = {};
    owner.show();
    finger(true, plus, y);
    owner.open(Section::Meters);
    owner.reports.clear();
    sim_run(1000);
    finger(false, plus, y);
    CHECK(owner.reports.empty(), "a deleted key reported");
}

static void check_slider() {
    const float x = kRight - 3 * kUnit - 8, y = 100, value_width = text_width("100 %", TextSize::k24) + 18;
    const float width = 3 * kUnit + 8 - value_width;
    const auto finger_at = [&](int percent) { return x + 20 + (width - 40) * (percent - 5) / 95; };
    owner.open(Section::Display);
    for (const int percent : {5, 6, 20, 50, 99, 100}) {
        owner.display.brightness = percent == 50 ? 10 : 50;
        owner.show();
        owner.reports.clear();
        finger(true, finger_at(percent), y);
        CHECK(owner.reports.size() == 1 && owner.display.brightness == percent, "a press at %d %% gave %d %%", percent,
              owner.display.brightness);
        sim_run(200);
        finger(false, finger_at(percent), y);
        CHECK(owner.reports.size() == 1, "a still finger reported %zu times", owner.reports.size());
    }
    // The edges of the touch area
    const lv_area_t area = to_px({x, 72, width, 56});
    const float left = (area.x1 + 0.5f) / kScale, right = (area.x2 + 0.5f) / kScale;
    const struct { Point at; int expected; } edges[] = {
        {{left, y}, 5}, {{right, y}, 100}, {{left, 72.4f}, 5}, {{right, 127.6f}, 100},
        {{left - kPixel, y}, 50}, {{right + kPixel, y}, 50}, {{x + 9, 71.6f}, 50}, {{x + 9, 128.4f}, 50}};
    for (const auto &edge : edges) {
        owner.display.brightness = 50;
        owner.show();
        tap(edge.at.x, edge.at.y);
        CHECK(owner.display.brightness == edge.expected, "a tap at %.1f,%.1f gave %d %%, not %d", edge.at.x, edge.at.y,
              owner.display.brightness, edge.expected);
    }
    // A drag that leaves the track, and its release outside
    owner.display.brightness = 50;
    owner.show();
    finger(true, finger_at(30), y);
    finger(true, finger_at(60), y);
    CHECK(owner.display.brightness == 60, "drag to 60 gave %d", owner.display.brightness);
    finger(true, finger_at(40), y + 250);
    CHECK(owner.display.brightness == 40, "drag below the track gave %d", owner.display.brightness);
    finger(true, 20, y);
    CHECK(owner.display.brightness == 5 && owner.section == Section::Display, "drag over the menu gave %d", owner.display.brightness);
    finger(false, 20, y);
    owner.reports.clear();
    finger(true, x - 30, y);  // Not from the track: dragging over it changes nothing
    finger(true, finger_at(70), y);
    finger(false, finger_at(70), y);
    CHECK(owner.reports.empty(), "a finger from outside moved the slider");
}

// What a change redraws must give the same picture as drawing everything
static void check_partial_redraw(const char *what) {
    sim_refresh_us();
    const auto partial = picture();
    lv_obj_invalidate(owner.screen);
    sim_refresh_us();
    CHECK(partial == picture(), "%s left something behind", what);
}

template <typename Change>
static void check_cost(const char *what, uint64_t most_pixels, Change change) {
    sim_refresh_us();
    sim_reset_stats();
    change();
    sim_refresh_us();
    std::printf("%-34s %2u areas %6llu pixels %3u draw tasks\n", what, sim_stats.areas,
                static_cast<unsigned long long>(sim_stats.pixels), sim_stats.tasks);
    CHECK(sim_stats.pixels <= most_pixels && sim_stats.areas < 10, "%s redraws too much", what);
    check_partial_redraw(what);
}

static void check_redraw() {
    const auto pixels = [](float logical) { return static_cast<uint64_t>(logical * kScale * kScale); };
    owner.open(Section::Display);
    owner.display = {.brightness = 78};
    owner.show();
    check_cost("same values again", 0, [] { owner.show(); owner.frame.show_mark(StateMark::None); });
    check_cost("brightness 78 to 79", pixels(4500), [] { owner.display.brightness = 79; owner.show(); });
    check_cost("brightness 79 to 5", pixels(14000), [] { owner.display.brightness = 5; owner.show(); });
    for (int percent = 5; percent < 100; percent += 7) {
        owner.display.brightness = percent + 1 + percent % 3;
        owner.show();
        check_partial_redraw("brightness");
    }
    check_cost("wake ON to OFF", pixels(13500), [] { owner.display.wake_on_transmit = false; owner.show(); });
    check_cost("screen off 15 to 30 min", pixels(4000), [] { owner.display.screen_off = ScreenOff::After30; owner.show(); });
    check_cost("screen off to Never", pixels(85000), [] { owner.display.screen_off = ScreenOff::Never; owner.show(); });
    check_cost("on the air", pixels(35000), [] {
        owner.display.on_air = true;
        owner.show();
        owner.frame.show_mark(StateMark::Transmit);
    });
    check_cost("refused, with a message", pixels(16000), [] { owner.frame.show_message({"ON AIR", MessageKind::Toast}); });
    check_cost("back to receive", pixels(35000), [] {
        owner.display.on_air = false;
        owner.show();
        owner.frame.show_mark(StateMark::None);
    });
    owner.audio = {};
    check_cost("audio levels opened", pixels(kWidth * kHeight), [] { owner.open(Section::Audio); });
    check_cost("USB input 5 to 6", pixels(4000), [] { owner.audio.levels[0] = 6; owner.show(); });
    check_cost("locked", pixels(120000), [] { owner.audio.radio.locked = true; owner.show(); });
    check_cost("unlocked", pixels(120000), [] { owner.audio.radio.locked = false; owner.show(); });
    check_cost("USB input 6 to 9, + gets dim", pixels(8000), [] { owner.audio.levels[0] = 9; owner.show(); });
    check_cost("link lost", pixels(290000), [] {
        owner.audio.radio.link = false;
        owner.show();
        owner.frame.show_mark(StateMark::LinkLost);
    });
    owner.audio = {};
    owner.frame.show_mark(StateMark::None);
}

static void check_refused_and_dead() {
    const float restart = kRight - kUnit, on = kRight - kUnit / 2, off = on - kUnit - 4;
    owner.open(Section::Display);
    owner.display = {.on_air = true};
    owner.show();
    owner.reports.clear();
    tap(restart, 388);
    CHECK(owner.reports.size() == 1 && owner.reports[0].row == 3, "the dim RESTART key must answer");

    owner.cw.radio.locked = true;
    owner.open(Section::Cw);
    owner.reports.clear();
    tap(off, 292);
    CHECK(owner.reports.size() == 1 && owner.reports[0].row == 2 && owner.reports[0].value == 0, "a refused row must answer");
    tap(kRight - 20, 100);
    CHECK(owner.reports.size() == 2 && owner.reports[1].row == 0, "a refused plus key must answer");

    owner.open(Section::Meters);  // PEP and peak fall time have no meaning without peak hold. The design gives them no touch
    owner.reports.clear();
    tap(off, 292);
    tap(kRight - 200, 388);
    CHECK(owner.reports.empty(), "a row without meaning reported %zu times", owner.reports.size());
    owner.meters.peak_hold = true;
    owner.show();
    tap(off, 292);
    tap(kRight - 200, 388);
    CHECK(owner.reports.size() == 2, "rows with a meaning again reported %zu times", owner.reports.size());
}

// A key that can transmit: no settings page has one yet
static void check_release_key() {
    owner.open(Section::Macros);  // An empty page
    int runs = 0;
    Key key;
    key.create(owner.screen, {300, 200, 100, 56}, {290, 190, 120, 76});
    key.set_action(Trigger::Release, {[](void *count) { ++*static_cast<int *>(count); }, &runs});
    finger(true, 295, 195);
    CHECK(runs == 0, "a release key acted on press");
    finger(false, 295, 195);
    CHECK(runs == 1, "a release key ran %d times", runs);
    finger(true, 350, 228);
    finger(true, 350, 300);
    finger(false, 350, 300);
    CHECK(runs == 1, "sliding off did not cancel");
    key.set_look(KeyLook::Dim, false);
    tap(350, 228);
    CHECK(runs == 1, "a key without touch ran");
}

static void check_sections() {
    int objects[kSectionCount];
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < static_cast<int>(kSectionCount); i++) {
            const float y = 56 + 53.0f * i;
            for (const Point &at : {Point{106, y + 26}, Point{0.4f, y + 0.5f}, Point{211.6f, y + 52.4f}}) {
                owner.opened.clear();
                tap(at.x, at.y);
                CHECK(owner.opened.size() == 1 && static_cast<int>(owner.opened[0]) == i, "menu item %d at %.1f,%.1f", i, at.x, at.y);
            }
            if (round == 0) objects[i] = object_count();
            CHECK(objects[i] == object_count(), "section %d has %d objects, was %d", i, object_count(), objects[i]);
        }
    }
    owner.closed = 0;
    for (const Point &at : {Point{154, 28}, Point{96.4f, 0.4f}, Point{211.6f, 53.6f}}) tap(at.x, at.y);
    CHECK(owner.closed == 3, "CLOSE answered %d of 3", owner.closed);
    tap(94, 28);
    CHECK(owner.closed == 3, "CLOSE answers outside its area");
}

static void check_heap() {
    static constexpr struct { Section section; const char *name; } kPages[] = {
        {Section::MainScreen, "Main screen"}, {Section::Meters, "Meters"}, {Section::Display, "Display"},
        {Section::Cw, "CW"}, {Section::Audio, "Audio levels"}, {Section::Cat, "CAT & transverter"}};
    owner.rows.close();
    const size_t empty = heap_used();
    for (const auto &page : kPages) {
        owner.open(page.section);
        const size_t open = heap_used() - empty;
        std::printf("%-20s %6zu bytes of heap, %2d objects\n", page.name, open, object_count());
        CHECK(open < 16 * 1024, "%s takes too much memory", page.name);
        owner.rows.close();
        CHECK(heap_used() <= empty + 256, "%s left %zu bytes behind", page.name, heap_used() - empty);
    }
}

int main() {
    start_display();
    owner.screen = create_screen();
    lv_screen_load(owner.screen);
    const size_t before = heap_used();
    owner.frame.create(owner.screen, {Owner::on_open, &owner}, {Owner::on_close, &owner});
    std::printf("menu and header: %zu bytes of heap, %d objects\n", heap_used() - before, object_count());
    owner.open(Section::Display);
    sim_run(100);
    check_display_keys();
    check_audio_keys();
    check_repeat();
    check_slider();
    check_refused_and_dead();
    check_release_key();
    check_sections();
    owner.cw = {};
    check_redraw();
    check_heap();
    std::printf("%s\n", failures == 0 ? "all settings checks passed" : "settings checks FAILED");
    return failures == 0 ? 0 : 1;
}
