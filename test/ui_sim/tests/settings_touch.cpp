// Touches the settings pages like a finger does, and checks what is reported, when, and how much is redrawn.
#include <malloc.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "settings/layout.h"
#include "settings/section_antennas.h"
#include "settings/section_audio.h"
#include "settings/section_cat.h"
#include "settings/section_cw.h"
#include "settings/section_display.h"
#include "settings/setting_columns.h"
#include "settings/settings_frame.h"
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
static constexpr float kRight = kWidth - 16, kUnit = 127;
static constexpr float kArrowWidth = (2 * kUnit + 4) * 0.26f;
// The editor: its keys, and their middle
static constexpr float kKeyY = 398, kKeyMiddle = 426;

// In the order of the menu of a build without the client, and with it
static constexpr Section kMenu[] = {Section::Display, Section::Audio,  Section::Cw,
                                    Section::Antennas, Section::Macros, Section::Cat};
static constexpr Section kClientMenu[] = {Section::Display,  Section::Audio,  Section::Cw,     Section::Waterfall,
                                          Section::Antennas, Section::Macros, Section::Remote, Section::Cat};

struct Report {
    int row, value;
    uint32_t time;
};

constexpr AudioValues kAudio = {.usb_input = 5, .usb_output = 5, .acc2_input = 5, .acc2_output = 5, .fm_mic_gain = 2};
constexpr CwValues kCw = {.sidetone = 5, .pitch_hz = 700, .filter_follows = true};
constexpr CatValues kCat = {
    .auto_information = AutoInformation::On, .arci_updates = true, .transverter = TransverterOffset::Off};

// Where a row stands on its page
static constexpr int place(DisplayRow row) { return static_cast<int>(row); }
static constexpr int place(CatRow row) { return static_cast<int>(row); }

// Stands in for the logic that owns the settings

struct Owner {
    lv_obj_t *screen = nullptr;
    SettingsFrame frame;
    SettingColumns columns;
    std::vector<int> chosen;
    Section section = Section::Display;
    DisplayValues display;
    AntennasValues antennas;
    CwValues cw = kCw;
    AudioValues audio = kAudio;
    CatValues cat = kCat;
    std::unique_ptr<AntennasPage> antennas_page;
    std::vector<Report> reports;
    std::vector<Section> opened;
    int closed = 0;

    void show_rows(std::span<const RowValue> values) {
        columns.show(values);
        frame.show_message(message_for(values));
    }

    void show() {
        switch (section) {
            case Section::Display: show_rows(display_rows(display)); break;
            case Section::Cw: show_rows(cw_rows(cw)); break;
            case Section::Audio: show_rows(audio_rows(audio)); break;
            case Section::Cat: show_rows(cat_rows(cat)); break;
            case Section::Antennas:
                antennas_page->show(antennas);
                frame.show_message(antennas_message(antennas));
                break;
            case Section::Macros: show_rows({}); break;
            case Section::Waterfall:
            case Section::Remote: break;  // Not in this menu
        }
    }

    static PageSpec page_of(Section section) {
        switch (section) {
            case Section::Display: return display_page();
            case Section::Cw: return cw_page();
            case Section::Audio: return audio_page();
            case Section::Cat: return cat_page();
            default: return {};
        }
    }

    void open(Section next, int row = 0) {
        section = next;
        antennas_page.reset();
        columns.close();
        if (const PageSpec page = page_of(next); !page.rows.empty()) {
            columns.open(screen, page, row, {on_row, this}, {on_chosen, this});
        }
        if (next == Section::Antennas) {
            antennas_page = std::make_unique<AntennasPage>();
            antennas_page->create(screen, {on_row, this});
        }
        frame.show_section(next);
        show();
    }

    static void on_chosen(void *context, int row) { static_cast<Owner *>(context)->chosen.push_back(row); }

    static void on_row(void *context, int row, int value) {
        Owner &owner = *static_cast<Owner *>(context);
        owner.reports.push_back({row, value, lv_tick_get()});
        if (owner.section == Section::Display) {
            DisplayValues &values = owner.display;
            switch (static_cast<DisplayRow>(row)) {
                case DisplayRow::Brightness: values.brightness = value; break;
                case DisplayRow::ScreenOff: values.screen_off = static_cast<ScreenOff>(value); break;
                case DisplayRow::WakeOnTransmit: values.wake_on_transmit = value != 0; break;
                case DisplayRow::SecondVfo: values.second_vfo_shown = static_cast<SecondVfoShown>(value); break;
                case DisplayRow::Filter: values.solid_filter = value != 0; break;
                case DisplayRow::Antenna: values.antenna_touch = static_cast<AntennaTouch>(value); break;
                case DisplayRow::KeyNames: values.key_names_shown = static_cast<KeyNamesShown>(value); break;
                case DisplayRow::MetersAtTop: values.meters_at_top = static_cast<MetersAtTop>(value); break;
                case DisplayRow::BesideFilter: values.beside_filter = static_cast<BesideFilter>(value); break;
                case DisplayRow::Smoothing: values.smoothing = value != 0; break;
                case DisplayRow::PeakHold: values.peak_hold = value != 0; break;
                case DisplayRow::Pep: values.pep = value != 0; break;
                case DisplayRow::PeakFallTime: values.peak_fall_ms = value; break;
            }
        }
        if (owner.section == Section::Antennas) {
            if (row == 0) owner.antennas.use_switch = value != 0;
            if (row == 1) owner.antennas.switch_antenna = value;
            if (row == 2) owner.antennas.radio_antenna = value;
        }
        if (owner.section == Section::Cw) {
            if (row == 0) owner.cw.filter_follows = value != 0;
            if (row == 1) owner.cw.sidetone = value;
            if (row == 2) owner.cw.pitch_hz = value;
        }
        if (owner.section == Section::Audio) {
            int *const levels[] = {&owner.audio.fm_mic_gain, &owner.audio.usb_input, &owner.audio.acc2_input,
                                   &owner.audio.usb_output, &owner.audio.acc2_output};
            *levels[row] = value;
        }
        if (owner.section == Section::Cat) {
            // As the logic that owns the settings does it
            if (row == place(CatRow::Restart) && owner.cat.radio.transmitting) {
                owner.frame.show_message({"ON AIR", MessageKind::Toast});
                return;
            }
            if (row == 1) owner.cat.auto_information = static_cast<AutoInformation>(value);
            if (row == 2) owner.cat.polling = value != 0;
            if (row == 3) owner.cat.arci_updates = value != 0;
            if (row == 4) owner.cat.transverter = static_cast<TransverterOffset>(value);
        }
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

// The longer column sets how far apart the rows of a page stand
static float pitch_of(Section section) {
    const PageSpec page = Owner::page_of(section);
    const int left = static_cast<int>(page.left);
    return settings_layout::row_pitch(std::max(left, static_cast<int>(page.rows.size()) - left));
}

// The middle of a row in the columns
static Point place_of(Section section, int row) {
    const int left = static_cast<int>(Owner::page_of(section).left);
    const float column = row < left ? 0 : 1, place = static_cast<float>(row < left ? row : row - left);
    const float pitch = pitch_of(section);
    return {settings_layout::kContentX + column * (settings_layout::kColumnWidth + settings_layout::kColumnGap) +
                settings_layout::kColumnWidth / 2,
            settings_layout::kFirstRowY + place * pitch + settings_layout::row_height(pitch) / 2};
}

// Gives a row the editor, by a finger on it
static void choose_row(int row) {
    const Point at = place_of(owner.section, row);
    tap(at.x, at.y);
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
            CHECK(right_report, "%s (section %d row %d) at %.1f,%.1f: %zu reports", target.name, static_cast<int>(owner.section), target.row,
                  at.x, at.y, owner.reports.size());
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
        {"screen off <", {two, kKeyY, kArrowWidth, 56}, 1, 1},
        {"screen off >", {kRight - kArrowWidth, kKeyY, kArrowWidth, 56}, 1, 3},
        {"wake OFF", {two, kKeyY, kUnit, 56}, 2, 0},
        {"wake ON", {kRight - kUnit, kKeyY, kUnit, 56}, 2, 1},
    };
    owner.open(Section::Display);
    for (const Target &target : targets) {
        check_targets({&target, 1}, [&] {
            choose_row(target.row);
            owner.display = {.brightness = 78, .wake_on_transmit = target.value == 0};
            owner.show();
        });
    }
    // The option that is already chosen, and the end of the list
    owner.display = {.screen_off = ScreenOff::After5};
    owner.show();
    choose_row(2);
    owner.reports.clear();
    tap(kRight - kUnit / 2, kKeyMiddle);
    choose_row(1);
    tap(two + 20, kKeyMiddle);
    CHECK(owner.reports.empty(), "keys that change nothing reported %zu times", owner.reports.size());

    const Target restart = {"restart", {two, kKeyY, 2 * kUnit + 4, 56}, place(CatRow::Restart), 0};
    owner.open(Section::Cat);
    check_targets({&restart, 1}, [&] {
        choose_row(restart.row);
        owner.cat = kCat;
        owner.show();
    });
}

static void check_audio_keys() {
    std::vector<Target> targets;
    for (int row = 0; row < 5; row++) {
        const int start = row == 0 ? 2 : 5;
        targets.push_back({"minus", {kRight - 2 * kUnit - 4, kKeyY, kArrowWidth, 56}, row, start - 1});
        targets.push_back({"plus", {kRight - kArrowWidth, kKeyY, kArrowWidth, 56}, row, start + 1});
    }
    owner.open(Section::Audio);
    for (const Target &target : targets) {
        check_targets({&target, 1}, [&] {
            choose_row(target.row);
            owner.audio = kAudio;
            owner.show();
        });
    }
}

// Every option of the other rows with keys, each pressed while another one is chosen
static void check_option_keys() {
    const float two = kRight - 2 * kUnit - 4;
    const auto check = [](Section section, const Target &target, auto choose) {
        owner.open(section, target.row);
        sim_run(kReadMs);  // The touch panel forgets the key of the page before
        check_targets({&target, 1}, [&] { choose(); owner.show(); });
        choose();
        owner.show();
        const float x = target.area.x + target.area.w / 2, y = target.area.y + target.area.h / 2;
        tap(x, y);
        owner.reports.clear();
        tap(x, y);
        CHECK(owner.reports.empty(), "section %d row %d: the chosen option reported", static_cast<int>(section), target.row);
    };
    for (const bool on : {false, true}) {
        const float x = on ? kRight - kUnit : two;
        const auto key = [&](int row) { return Target{on ? "ON" : "OFF", {x, kKeyY, kUnit, 56}, row, on}; };
        const auto display = [&](DisplayRow row, auto choose) { check(Section::Display, key(place(row)), choose); };
        display(DisplayRow::SecondVfo, [&] { owner.display.second_vfo_shown = static_cast<SecondVfoShown>(!on); });
        display(DisplayRow::Filter, [&] { owner.display.solid_filter = !on; });
        display(DisplayRow::Antenna, [&] { owner.display.antenna_touch = static_cast<AntennaTouch>(!on); });
        display(DisplayRow::MetersAtTop, [&] { owner.display.meters_at_top = static_cast<MetersAtTop>(!on); });
        display(DisplayRow::BesideFilter, [&] {
            owner.display.meters_at_top = MetersAtTop::OneLarge;
            owner.display.beside_filter = static_cast<BesideFilter>(!on);
        });
        display(DisplayRow::Smoothing, [&] { owner.display.smoothing = !on; });
        display(DisplayRow::PeakHold, [&] { owner.display.peak_hold = !on; });
        display(DisplayRow::Pep, [&] {
            owner.display.peak_hold = true;
            owner.display.pep = !on;
        });
        check(Section::Cw, key(0), [&] { owner.cw.filter_follows = !on; });
        check(Section::Cat, key(2), [&] { owner.cat.polling = !on; });
        check(Section::Cat, key(3), [&] { owner.cat.arci_updates = !on; });
        check(Section::Antennas, {on ? "ON" : "OFF", {x, 408, kUnit, 56}, 0, on},
              [&] { owner.antennas = {.use_switch = !on, .switch_answers = true}; });
    }
    // Three keys are not all equally wide: a long text takes more
    const auto third = [](const char *name, std::span<const RowSpec> specs, int row, int option) {
        const OptionWidths widths = option_widths(specs[row]);
        float x = kRight - control_width(specs[row]);
        for (int i = 0; i < option; i++) x += widths[i] + 4;
        return Target{name, {x, kKeyY, widths[option], 56}, row, option};
    };
    for (int option = 0; option < 4; option++) {
        const Target names = third("names", display_page().rows, place(DisplayRow::KeyNames), option);
        check(Section::Display, names, [&] { owner.display.key_names_shown = static_cast<KeyNamesShown>((option + 1) % 4); });
    }
    for (int option = 0; option < 3; option++) {
        const Target auto_information = third("AI", cat_page().rows, 1, option);
        check(Section::Cat, auto_information, [&] { owner.cat.auto_information = static_cast<AutoInformation>((option + 1) % 3); });
        const Target transverter = third("transverter", cat_page().rows, 4, option);
        check(Section::Cat, transverter, [&] { owner.cat.transverter = static_cast<TransverterOffset>((option + 1) % 3); });
    }
    sim_run(kReadMs);  // The touch panel forgets the last key
    owner.display = {};
    owner.cat = kCat;
    owner.cw = kCw;
    owner.antennas = {};
}

// A finger anywhere on a row of the columns gives it the editor, also between two rows, and changes nothing
static void check_choosing() {
    using namespace settings_layout;
    for (const Section section : kMenu) {
        const int count = static_cast<int>(Owner::page_of(section).rows.size());
        if (count == 0) continue;
        owner.open(section);
        owner.reports.clear();
        for (int row = 0; row < count; row++) {
            const Point at = place_of(section, row);
            const float half = kColumnWidth / 2 - 1, edge = pitch_of(section) / 2 - 1;
            for (const Point &point : {at, Point{at.x - half, at.y - edge}, Point{at.x + half, at.y + edge}}) {
                choose_row(row == 0 ? count - 1 : 0);
                owner.chosen.clear();
                tap(point.x, point.y);
                CHECK(owner.columns.chosen() == row && owner.chosen.size() == 1 && owner.chosen[0] == row,
                      "section %d: a finger at %.1f,%.1f chose row %d, not %d", static_cast<int>(section), point.x,
                      point.y, owner.columns.chosen(), row);
            }
            const int objects = object_count();
            choose_row(row);
            CHECK(objects == object_count(), "choosing row %d again made objects", row);
        }
        CHECK(owner.reports.empty(), "choosing a row changed a setting, section %d", static_cast<int>(section));
    }
}

// Both ends of every level: the value stops there, and one step back works
static void check_limits() {
    const float minus = kRight - 2 * kUnit + 16, plus = kRight - 20;
    const struct { Section section; int row; int min, max, step; int &value; } kLevels[] = {
        {Section::Cw, 1, 0, 20, 1, owner.cw.sidetone},
        {Section::Cw, 2, 300, 1000, 50, owner.cw.pitch_hz},
        {Section::Audio, 0, 1, 3, 1, owner.audio.fm_mic_gain},
        {Section::Audio, 1, 0, 9, 1, owner.audio.usb_input},
        {Section::Audio, 2, 0, 9, 1, owner.audio.acc2_input},
        {Section::Audio, 3, 0, 9, 1, owner.audio.usb_output},
        {Section::Audio, 4, 0, 9, 1, owner.audio.acc2_output},
    };
    for (const auto &level : kLevels) {
        owner.open(level.section, level.row);
        for (const int direction : {-1, 1}) {
            const float key = direction < 0 ? minus : plus, back = direction < 0 ? plus : minus;
            const int end = direction < 0 ? level.min : level.max;
            level.value = end - direction * level.step;
            owner.show();
            owner.reports.clear();
            tap(key, kKeyMiddle);
            tap(key, kKeyMiddle);
            CHECK(owner.reports.size() == 1 && owner.reports[0].row == level.row && level.value == end,
                  "section %d row %d must stop at %d, is %d", static_cast<int>(level.section), level.row, end, level.value);
            tap(back, kKeyMiddle);
            CHECK(level.value == end - direction * level.step, "one step back from %d gave %d", end, level.value);
        }
        level.value = kNotKnown;  // From here a step would set a level nobody asked for
        owner.show();
        owner.reports.clear();
        tap(minus, kKeyMiddle);
        tap(plus, kKeyMiddle);
        CHECK(owner.reports.empty(), "a level that is not known reported %zu times", owner.reports.size());
    }
    owner.open(Section::Cw, 2);  // A pitch between two steps, which the radio cannot send but a saved value could be
    owner.cw.pitch_hz = 720;
    owner.show();
    tap(plus, kKeyMiddle);
    CHECK(owner.cw.pitch_hz == 750, "up from 720 gave %d", owner.cw.pitch_hz);
    owner.cw = kCw;
    owner.audio = kAudio;

    owner.open(Section::Display, place(DisplayRow::PeakFallTime));
    owner.display = {.peak_hold = true};
    owner.show();
    const float track = 3 * kUnit + 8 - std::ceil(text_width("30.0 s", TextSize::k24, Weight::Wide)) - 18;
    tap(kRight - 3 * kUnit - 6, kKeyMiddle);
    CHECK(owner.display.peak_fall_ms == 10, "the shortest fall time is %d", owner.display.peak_fall_ms);
    tap(kRight - 3 * kUnit - 8 + track - 2, kKeyMiddle);
    CHECK(owner.display.peak_fall_ms == 1000, "the longest fall time is %d", owner.display.peak_fall_ms);
    owner.display = {};
}

static AntennasValues switch_values() {
    return {.use_switch = true,
            .switch_answers = true,
            .switch_antenna = 1,
            .names = {"Triband", "Inverted V", "Fan Dipole", "Vertical", "DXC", "Inverted L", "Relay 7", "Relay 8"},
            .available = {true, false, true, true}};
}

static void check_antennas() {
    const float x = 232, width = (kRight - x - 8) / 2;
    const auto area = [&](int i, float height) { return Rect{x + (i % 2) * (width + 8), 56 + (i / 2) * (height + 8), width, height}; };
    const auto tap_key = [&](int i, float height) { tap(area(i, height).x + width / 2, area(i, height).y + height / 2); };
    owner.antennas = switch_values();
    owner.open(Section::Antennas);
    const Target of_switch[] = {{"antenna 3", area(2, 74), 1, 3}, {"antenna 4", area(3, 74), 1, 4}};
    for (const Target &target : of_switch) {
        check_targets({&target, 1}, [] { owner.antennas = switch_values(); owner.show(); });
    }
    owner.antennas = switch_values();
    owner.show();
    owner.reports.clear();
    for (const int i : {0, 1, 4, 5, 6, 7}) tap_key(i, 74);
    CHECK(owner.reports.empty(), "the chosen and the unavailable antennas reported %zu times", owner.reports.size());

    owner.antennas.radio.transmitting = true;
    owner.show();
    tap_key(2, 74);
    CHECK(owner.reports.size() == 1 && owner.reports[0].value == 3, "a refused antenna must answer");
    owner.antennas = switch_values();
    owner.antennas.switch_answers = false;
    owner.show();
    owner.reports.clear();
    owner.antennas.radio_antenna = 0;
    owner.show();
    tap_key(1, 96);
    CHECK(owner.reports.empty(), "a touch right after the keys changed reported");
    sim_run(500);
    tap_key(1, 96);
    CHECK(owner.reports.size() == 1 && owner.reports[0].row == static_cast<int>(AntennasRow::RadioAntenna) && owner.reports[0].value == 1,
          "a switch that does not answer must leave ANT 1 and ANT 2");
    owner.reports.clear();

    // The keys change under the finger that switches it off
    tap(kRight - kUnit * 1.5f, 436);
    CHECK(!owner.antennas.use_switch, "OFF must switch the antenna switch off");
    owner.antennas.radio_antenna = 0;
    owner.show();
    const Target second = {"ANT 2", area(1, 96), 2, 1}, first = {"ANT 1", area(0, 96), 2, 0};
    check_targets({&second, 1}, [] { owner.antennas.radio_antenna = 0; owner.show(); });
    check_targets({&first, 1}, [] { owner.antennas.radio_antenna = 1; owner.show(); });
    check_targets({&first, 1}, [] { owner.antennas.radio_antenna = kNotKnown; owner.show(); });
    owner.antennas.radio_antenna = 0;
    owner.show();
    owner.reports.clear();
    tap_key(0, 96);
    CHECK(owner.reports.empty(), "the connector in use reported");
    owner.antennas.radio.power = false;
    owner.show();
    tap_key(1, 96);
    CHECK(owner.reports.size() == 1, "a refused connector must answer");
    owner.antennas = {};
}

static void check_repeat() {
    const float plus = kRight - 20, minus = kRight - 2 * kUnit + 16, y = kKeyMiddle;
    owner.open(Section::Audio, 1);
    owner.audio = kAudio;
    owner.audio.usb_input = 0;
    owner.show();
    owner.reports.clear();
    finger(true, plus, y);
    CHECK(owner.reports.size() == 1, "plus must act at once");
    sim_run(500);
    finger(true, plus - 300, y - 200);  // Sliding off does not stop it, as in the design
    sim_run(2000);
    CHECK(owner.reports.size() == 9 && owner.audio.usb_input == 9, "held to the end: %zu reports, value %d",
          owner.reports.size(), owner.audio.usb_input);
    std::printf("hold +: reports after");
    for (size_t i = 1; i < owner.reports.size(); i++) {
        const uint32_t after = owner.reports[i].time - owner.reports[0].time, wanted = 450 + 90 * (i - 1);
        std::printf(" %u", after);
        CHECK(after >= wanted && after <= wanted + 2 * i, "repeat %zu came after %u ms, not %u", i, after, wanted);
    }
    std::printf(" ms\n");
    finger(false, plus, y);
    tap(minus, y);
    CHECK(owner.audio.usb_input == 8, "minus after the end was reached: %d", owner.audio.usb_input);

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

    owner.open(Section::Display, 1);  // Arrow keys do not repeat in the design
    owner.display = {.screen_off = ScreenOff::After5};
    owner.show();
    owner.reports.clear();
    finger(true, plus, y);
    sim_run(1500);
    finger(false, plus, y);
    CHECK(owner.reports.size() == 1, "an arrow key repeated: %zu reports", owner.reports.size());

    owner.open(Section::Audio, 1);  // Opening another section while a key is held
    owner.audio = kAudio;
    owner.show();
    finger(true, plus, y);
    owner.open(Section::Display, place(DisplayRow::MetersAtTop));
    owner.reports.clear();
    sim_run(1000);
    finger(false, plus, y);
    CHECK(owner.reports.empty(), "a deleted key reported");
}

static void check_slider() {
    const float x = kRight - 3 * kUnit - 8, y = kKeyMiddle, value_width = std::ceil(text_width("100 %", TextSize::k24, Weight::Wide)) + 18;
    const float width = 3 * kUnit + 8 - value_width;
    const auto finger_at = [&](int percent) { return x + 20 + (width - 40) * (percent - 5) / 95; };
    owner.open(Section::Display);
    sim_run(kReadMs);  // The touch panel forgets the page before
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
    const lv_area_t area = to_px({x, kKeyY, width, 56});
    const float left = (area.x1 + 0.5f) / kScale, right = (area.x2 + 0.5f) / kScale;
    const struct { Point at; int expected; } edges[] = {
        {{left, y}, 5}, {{right, y}, 100}, {{left, kKeyY + 0.4f}, 5}, {{right, kKeyY + 55.6f}, 100},
        {{left - kPixel, y}, 50}, {{right + kPixel, y}, 50}, {{x + 9, kKeyY - 0.4f}, 50}, {{x + 9, kKeyY + 56.4f}, 50}};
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
    finger(true, finger_at(40), y - 250);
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
static void check_cost(const char *what, uint64_t most_pixels, Change change, uint32_t most_areas = 9) {
    sim_refresh_us();
    sim_reset_stats();
    change();
    sim_refresh_us();
    std::printf("%-34s %2u areas %6llu pixels %3u draw tasks\n", what, sim_stats.areas,
                static_cast<unsigned long long>(sim_stats.pixels), sim_stats.tasks);
    CHECK(sim_stats.pixels <= most_pixels && sim_stats.areas <= most_areas, "%s redraws too much", what);
    check_partial_redraw(what);
}

static void check_redraw() {
    const auto pixels = [](float logical) { return static_cast<uint64_t>(logical * kScale * kScale); };
    // A row of the columns that changes its value
    // Rounded out to whole pixels. The rows of Display stand closer than those of the other pages
    const float kRow = settings_layout::kColumnWidth * pitch_of(Section::Display) + 600;
    constexpr float kWideRow = settings_layout::kColumnWidth * settings_layout::kRowPitch + 600;
    owner.open(Section::Display);
    owner.display = {.brightness = 78};
    owner.show();
    check_cost("same values again", 0, [] { owner.show(); owner.frame.show_mark(StateMark::None); });
    check_cost("brightness 78 to 79", pixels(kRow + 4500), [] { owner.display.brightness = 79; owner.show(); });
    check_cost("brightness 79 to 5", pixels(kRow + 14000), [] { owner.display.brightness = 5; owner.show(); });
    for (int percent = 5; percent < 100; percent += 7) {
        owner.display.brightness = percent + 1 + percent % 3;
        owner.show();
        check_partial_redraw("brightness");
    }
    // Rows without the editor: only their own place
    check_cost("wake ON to OFF, not chosen", pixels(kRow), [] { owner.display.wake_on_transmit = false; owner.show(); }, 1);
    check_cost("screen off 15 to 30, not chosen", pixels(kRow), [] { owner.display.screen_off = ScreenOff::After30; owner.show(); }, 1);
    // The two rows and the editor. LVGL also draws the corner where a new object stands before it is placed
    check_cost("another row chosen", pixels(165000), [] { choose_row(2); });
    check_cost("wake OFF to ON", pixels(kRow + 2 * kUnit * 56), [] { owner.display.wake_on_transmit = true; owner.show(); });
    choose_row(1);
    check_cost("screen off 30 to 15 min", pixels(kRow + 4000), [] { owner.display.screen_off = ScreenOff::After15; owner.show(); });
    owner.cat = kCat;
    check_cost("CAT & system opened", pixels(kWidth * kHeight), [] { owner.open(Section::Cat, 1); });
    // Two rows go dead: the transverter offset and the restart
    check_cost("on the air", pixels(35000 + kWideRow), [] {
        owner.cat.radio.transmitting = true;
        owner.show();
        owner.frame.show_mark(StateMark::Transmit);
    });
    check_cost("refused, with a message", pixels(16000), [] { owner.frame.show_message({"ON AIR", MessageKind::Toast}); });
    check_cost("back to receive", pixels(35000 + kWideRow), [] {
        owner.cat.radio.transmitting = false;
        owner.show();
        owner.frame.show_mark(StateMark::None);
    });
    owner.audio = kAudio;
    check_cost("audio levels opened", pixels(kWidth * kHeight), [] { owner.open(Section::Audio, 1); });
    check_cost("Radio USB TX 5 to 6", pixels(kWideRow + 4000), [] { owner.audio.usb_input = 6; owner.show(); });
    check_cost("Radio USB RX, not chosen", pixels(kWideRow), [] { owner.audio.usb_output = 6; owner.show(); }, 1);
    check_cost("locked", pixels(120000), [] { owner.audio.radio.locked = true; owner.show(); });
    check_cost("unlocked", pixels(120000), [] { owner.audio.radio.locked = false; owner.show(); });
    check_cost("Radio USB TX 6 to 9, + gets dim", pixels(kWideRow + 8000),
               [] { owner.audio.usb_input = 9; owner.show(); });
    check_cost("link lost", pixels(290000), [] {
        owner.audio.radio.link = false;
        owner.show();
        owner.frame.show_mark(StateMark::LinkLost);
    });
    owner.audio = kAudio;
    owner.frame.show_mark(StateMark::None);

    owner.antennas = switch_values();
    owner.open(Section::Antennas);
    check_cost("same antennas again", 0, [] { owner.show(); });
    check_cost("antenna 1 to 3", pixels(2 * 74 * 312), [] { owner.antennas.switch_antenna = 3; owner.show(); });
    check_cost("one antenna gets another name", pixels(74 * 312), [] { owner.antennas.names[4] = "Beverage"; owner.show(); });
    // The change of a whole page has more areas, still far below the LV_INV_BUF_SIZE of 64
    check_cost("the switch stops answering", pixels(230000), [] { owner.antennas.switch_answers = false; owner.show(); }, 12);
    check_cost("switch off", pixels(60000), [] { owner.antennas.use_switch = false; owner.show(); });
    check_cost("ANT 2", pixels(2 * 96 * 312), [] { owner.antennas.radio_antenna = 1; owner.show(); });
    owner.antennas = {};
    owner.open(Section::Cat, 1);
    check_cost("AI2 to AI4, with another note", pixels(kWideRow + 36000), [] {
        owner.cat.auto_information = AutoInformation::OnWithBackup;
        owner.show();
    });
    owner.cat = kCat;
    owner.audio = {};
    owner.open(Section::Audio);
    check_cost("levels are told by the radio", pixels(95000), [] { owner.audio = kAudio; owner.show(); }, 15);
}

static void check_refused_and_dead() {
    const float restart = kRight - kUnit, on = kRight - kUnit / 2, off = on - kUnit - 4;
    owner.open(Section::Cat, place(CatRow::Restart));
    owner.cat.radio.transmitting = true;
    owner.show();
    sim_run(kReadMs);  // The touch panel forgets the page before
    owner.reports.clear();
    tap(restart, kKeyMiddle);
    CHECK(owner.reports.size() == 1 && owner.reports[0].row == place(CatRow::Restart), "the dim RESTART key must answer");
    owner.cat = kCat;

    owner.cw.radio.locked = true;
    owner.open(Section::Cw, 0);
    owner.reports.clear();
    tap(off, kKeyMiddle);
    CHECK(owner.reports.size() == 1 && owner.reports[0].row == 0 && owner.reports[0].value == 0, "a refused row must answer");
    choose_row(1);
    tap(kRight - 20, kKeyMiddle);
    CHECK(owner.reports.size() == 2 && owner.reports[1].row == 1, "a refused plus key must answer");

    // PEP and peak fall time have no meaning without peak hold. The design gives them no touch
    owner.open(Section::Display, place(DisplayRow::Pep));
    owner.reports.clear();
    tap(off, kKeyMiddle);
    choose_row(place(DisplayRow::PeakFallTime));
    tap(kRight - 200, kKeyMiddle);
    CHECK(owner.reports.empty(), "a row without meaning reported %zu times", owner.reports.size());
    owner.display.peak_hold = true;
    owner.show();
    tap(kRight - 200, kKeyMiddle);
    choose_row(place(DisplayRow::Pep));
    tap(off, kKeyMiddle);
    CHECK(owner.reports.size() == 2, "rows with a meaning again reported %zu times", owner.reports.size());
    owner.display = {};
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

// The names in the menu stay clear of the right edge
static bool menu_is_clear() {
    sim_refresh_us();
    const auto pixels = picture();
    bool clear = true;
    for (int y = to_px({0, 56, 1, 1}).y1; y < kScreenHeightPx; y++) {
        const uint16_t *line = &pixels[static_cast<size_t>(y) * kScreenWidthPx];
        const lv_area_t space = to_px({200, 0, 12, 1});
        for (int x = space.x1; x <= space.x2; x++) clear &= line[x] == line[space.x2];
    }
    return clear;
}

static void check_menu_margin() {
    owner.open(Section::Display);
    CHECK(menu_is_clear(), "a name in the menu comes too near to the edge");
    // The menu with the client has longer names, and one item more
    lv_obj_t *screen = create_screen();
    SettingsFrame frame;
    frame.create(screen, {}, {}, true);
    frame.show_section(Section::Waterfall);
    lv_screen_load(screen);
    CHECK(menu_is_clear(), "a name in the menu with the client comes too near to the edge");
    lv_screen_load(owner.screen);
    lv_obj_delete(screen);
}

static void check_sections() {
    constexpr int kCount = static_cast<int>(std::size(kMenu));
    static_assert(kCount == kSectionCount - kClientSections);
    const float height = (kHeight - 56) / kCount;
    int objects[kCount];
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < kCount; i++) {
            const float y = 56 + height * static_cast<float>(i);
            for (const Point &at : {Point{106, y + height / 2}, Point{0.4f, y + 1}, Point{211.6f, y + height - 1}}) {
                owner.opened.clear();
                tap(at.x, at.y);
                CHECK(owner.opened.size() == 1 && owner.opened[0] == kMenu[i], "menu item %d at %.1f,%.1f", i, at.x, at.y);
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

// The knob goes through a menu in its order, round at both ends
static void check_menu_knob(const SettingsFrame &frame, std::span<const Section> menu) {
    const int count = static_cast<int>(menu.size());
    for (int i = 0; i < count; i++) {
        const Section right = frame.next(menu[i], 1), left = frame.next(menu[i], -1);
        CHECK(right == menu[(i + 1) % count] && left == menu[(i + count - 1) % count],
              "menu of %d items, item %d: the knob goes to section %d and %d", count, i, static_cast<int>(right),
              static_cast<int>(left));
    }
}

// With the client the menu has two items more
static void check_client_menu() {
    static_assert(std::size(kClientMenu) == kSectionCount);
    check_menu_knob(owner.frame, kMenu);
    std::vector<Section> opened;
    lv_obj_t *screen = create_screen();
    SettingsFrame frame;
    frame.create(screen, {[](void *list, Section section) { static_cast<std::vector<Section> *>(list)->push_back(section); },
                          &opened},
                 {}, true);
    lv_screen_load(screen);
    sim_run(kReadMs);
    const float height = (kHeight - 56) / kSectionCount;
    for (size_t i = 0; i < kSectionCount; i++) {
        const float top = 56 + height * static_cast<float>(i);
        for (const float y : {top + 1, top + height / 2, top + height - 1}) {
            opened.clear();
            tap(106, y);
            CHECK(opened.size() == 1 && opened[0] == kClientMenu[i], "menu item %zu with the client, at %.1f", i, y);
        }
    }
    check_menu_knob(frame, kClientMenu);
    lv_screen_load(owner.screen);
    lv_obj_delete(screen);
    sim_run(kReadMs);
}

static void check_heap() {
    static constexpr struct { Section section; const char *name; } kPages[] = {
        {Section::Display, "Display"}, {Section::Antennas, "Antennas"}, {Section::Cw, "CW"},
        {Section::Audio, "Audio"},     {Section::Cat, "CAT & system"}};
    owner.antennas = switch_values();
    owner.columns.close();
    const size_t empty = heap_used();
    for (const auto &page : kPages) {
        owner.open(page.section);
        const size_t open = heap_used() - empty;
        std::printf("%-20s %6zu bytes of heap, %2d objects\n", page.name, open, object_count());
        CHECK(open < 16 * 1024, "%s takes too much memory", page.name);
        owner.antennas_page.reset();
        owner.columns.close();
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
    check_option_keys();
    check_choosing();
    check_limits();
    check_antennas();
    check_repeat();
    check_slider();
    check_refused_and_dead();
    check_release_key();
    check_menu_margin();
    check_sections();
    check_client_menu();
    owner.cw = kCw;
    check_redraw();
    check_heap();
    std::printf("%s\n", failures == 0 ? "all settings checks passed" : "settings checks FAILED");
    return failures == 0 ? 0 : 1;
}
