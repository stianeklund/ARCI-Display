// Fingers on the large filter: every handle has its place, and the commands for the radio.
#include "model/large_filter_bench.h"

namespace {

// ---- Places for the finger

void check_zones(Bench &bench) {
    int filters = 0, narrow = 0;
    float least = kWidth, roomy = kWidth;  // roomy: when the lines are not close
    for (const Form form : {Form::Filter, Form::Knob, Form::Notch}) {
        for (const int mode : {2, 3, 4, 5, 6}) {
            for (const bool width_shift : {false, true}) {
                for (int i = 0; i < 14; i++) {
                    for (int position = 0; position < 128; position += 3) {
                        FilterReadings r = kSsb;
                        r.cat_mode = mode;
                        r.width_shift = width_shift;
                        r.sl = i;
                        r.sh = (i * 3) % 14;
                        r.fw_hz = std::array{50, 80, 100, 250, 500, 1000, 1500, 2500}[i % 8];
                        r.shift_hz = 300 + i * 50;
                        r.notch = 2;
                        r.notch_position = position;
                        radio::FilterEditor editor;
                        editor.set_radio(r);
                        const auto at = LargeFilterLayout::of(large_filter_data(editor, form, {}, true));
                        const float from = form == Form::Knob ? 0 : form == Form::Filter ? 138 : 228, to = form == Form::Knob ? kWidth : kWidth - 113;
                        float end = from;
                        float apart = kWidth, narrowest = kWidth;
                        for (size_t z = 1; z < at.touch().size(); z++) apart = std::min(apart, at.touch()[z].anchor - at.touch()[z - 1].anchor);
                        for (const auto &zone : at.touch()) {
                            narrowest = std::min(narrowest, zone.right - zone.left);
                            if (zone.left < end - 0.01f || zone.right > to) {
                                check(false, "places overlap or stand outside: mode " + std::to_string(mode) + ", " + std::to_string(i));
                                return;
                            }
                            end = zone.right;
                        }
                        least = std::min(least, narrowest);
                        narrow += narrowest < 55.99f;
                        if (apart > 61) roomy = std::min(roomy, narrowest);
                        filters++;
                    }
                }
            }
        }
    }
    check(roomy > 55.99f, "a handle has only " + std::to_string(roomy));
    check(least > 29.99f, "a handle near others has only " + std::to_string(least));
    std::printf("%d filters: every handle has 56 or more, in %d with lines close to each other %.0f or more\n", filters, narrow, least);

    // The notch near the high cut: a finger between them takes the nearest
    bench.open(Form::Filter, with(with(kSsb, &FilterReadings::notch, 2), &FilterReadings::notch_position, 104));
    const auto at = LargeFilterLayout::of(bench.data());
    const float notch = at.lines[LargeFilterLayout::kNotch].x, high = at.high, middle = (notch + high) / 2;
    check(high - notch > 20 && high - notch < 60, "the notch does not stand near the high cut");
    for (const float x : {middle - 1.5f, middle + 1.5f}) {
        finger(true, {x, kRulerY});
        check(bench.active == (x < middle ? FilterControl::Notch : FilterControl::HighCut), "not the nearest handle");
        finger(false, {x, kRulerY});
    }
}

// Mirrored for the lower sideband, all that stands on the ruler is on the other side of it, and no place for a finger
// overlaps another one
void check_mirrored() {
    using Layout = LargeFilterLayout;
    Faults wrong{"the mirrored filter is not the usual one turned round"}, places{"mirrored places overlap"};
    for (const Form form : {Form::Filter, Form::Knob, Form::Notch}) {
        for_each_filter([&](const FilterReadings &r) {
            if (form == Form::Notch && r.notch < 2) return;
            radio::FilterEditor editor;
            editor.set_radio(r);
            Data data = large_filter_data(editor, form, {}, true);
            const auto usual = Layout::of(data);
            data.mirrored = true;
            const auto at = Layout::of(data);
            const auto turned = [&usual](float x, float other) { return std::abs(x - (usual.left + usual.right - other)) < 0.01f; };
            bool good = turned(at.low, usual.high) && turned(at.high, usual.low) &&
                        turned(at.place(static_cast<float>(data.low_hz)), usual.place(static_cast<float>(data.low_hz)));
            for (size_t i = 0; i < Layout::kLines; i++) {
                good &= at.lines[i].shown == usual.lines[i].shown && (!at.lines[i].shown || turned(at.lines[i].x, usual.lines[i].x));
            }
            for (const size_t i : {Layout::kLowFigure, Layout::kLowWord, Layout::kHighFigure, Layout::kHighWord, Layout::kNotchWord}) {
                const Rect a = at.labels[i].area(), b = usual.labels[i].area();
                good &= a.w == b.w && (a.w == 0 || turned(a.x, b.x + b.w));
            }
            good &= at.labels[Layout::kName] == usual.labels[Layout::kName] && at.touch().size() == usual.touch().size();
            if (!good) wrong.add(name_of(form, r));
            float end = -1;
            for (const auto &zone : at.touch()) {
                if (zone.left < end - 0.01f || zone.right < zone.left) places.add(name_of(form, r));
                end = zone.right;
            }
        });
    }
}

// A finger exactly on a line takes what belongs to it, when no other line is closer than a finger can aim
void check_lines(Bench &bench, bool mirrored = false) {
    using Layout = LargeFilterLayout;
    Faults wrong{"a finger on a line takes something else"};
    for (const Form form : {Form::Filter, Form::Knob}) {
        for_each_filter([&](const FilterReadings &r) {
            radio::FilterEditor editor;
            editor.set_radio(r);
            Data data = large_filter_data(editor, form, {}, true);
            data.mirrored = mirrored;
            const auto at = Layout::of(data);
            for (size_t i = 0; i < Layout::kLines; i++) {
                const float x = at.lines[i].x;
                bool alone = at.lines[i].shown;
                for (size_t j = 0; j < Layout::kLines; j++) alone &= j == i || !at.lines[j].shown || std::abs(at.lines[j].x - x) >= 20;
                if (!alone) continue;
                FilterHandle taken = FilterHandle::None;
                for (const auto &zone : at.touch()) {
                    if (x >= zone.left && x < zone.right) taken = zone.handle;
                }
                const bool cuts = has_control(filter_view(r).kind, FilterControl::LowCut);
                // The left half of a narrow filter has the shift
                const bool good = i == Layout::kNotch  ? taken == FilterHandle::Notch
                                  : cuts               ? taken == (i == Layout::kLow ? FilterHandle::LowCut : FilterHandle::HighCut)
                                                       : taken == FilterHandle::Width || (taken == FilterHandle::Shift && i == Layout::kLow);
                if (!good) wrong.add(name_of(form, r));
            }
        });
    }

    if (mirrored) return;

    // The same with a finger: CW, 650 to 750 Hz, notch at 830 Hz
    bench.open(Form::Filter, with(with(with(kCw, &FilterReadings::fw_hz, 100), &FilterReadings::notch, 2), &FilterReadings::notch_position, 25));
    const float x = Layout::of(bench.data()).lines[Layout::kNotch].x;
    finger(true, {x, kRulerY});
    slide({x, kRulerY}, x + 30);
    finger(false, {x + 30, kRulerY}, 600);
    const std::string sent = bench.commands();
    check(sent.starts_with("BP") && bench.data().width_hz == 100, "a pull at the notch line sends " + sent);
}

// The notch line stands where the ruler has its frequency, also far from a CW filter
void check_notch_place(Bench &bench) {
    Faults wrong{"the notch line does not stand at its frequency"};
    for (const Form form : {Form::Filter, Form::Knob, Form::Notch}) {
        for_each_filter([&](const FilterReadings &r) {
            if (r.notch < 2) return;
            radio::FilterEditor editor;
            editor.set_radio(r);
            const Data data = large_filter_data(editor, form, {}, true);
            const bool shown = data.notch_hz > 0, fits = shown && data.notch_hz >= data.ruler.from_hz && data.notch_hz <= data.ruler.to_hz;
            if (shown ? !fits : form == Form::Notch) wrong.add(name_of(form, r));
        });
    }

    // 1660 Hz, left over from SSB. It comes with the finger at once and stays under it
    bench.open(Form::Notch, with(with(kCw, &FilterReadings::notch, 2), &FilterReadings::notch_position, 64));
    const Point at = {LargeFilterLayout::of(bench.data()).lines[LargeFilterLayout::kNotch].x, kRulerY};
    finger(true, at);
    for (int i = 1; i <= 80; i++) {
        finger(true, {at.x - i, at.y}, 20);
        const float line = LargeFilterLayout::of(bench.data()).lines[LargeFilterLayout::kNotch].x;
        if (i > 4 && std::abs(line - (at.x - i)) > 5) {
            check(false, "the notch line is " + std::to_string(line - (at.x - i)) + " away from the finger after " + std::to_string(i));
            break;
        }
    }
    finger(false, {at.x - 80, at.y}, 600);
}

// ---- Fingers

struct Table {
    const char *what;
    FilterReadings readings;
    FilterHandle handle;
    int FilterReadings::*field;
    std::vector<int> steps;
};

std::vector<Table> tables() {
    const auto numbers = [](int count) {
        std::vector<int> all(count);
        for (int i = 0; i < count; i++) all[i] = i;
        return all;
    };
    FilterReadings width_shift = kSsb, am = kSsb, fm = kSsb, fsk = kCw;
    width_shift.width_shift = true;
    width_shift.sh = 5;
    am.cat_mode = 5;
    am.sh = am.sl = 1;
    fm.cat_mode = 4;
    fsk.cat_mode = 6;
    const std::vector<int> widths = {50, 80, 100, 150, 200, 250, 300, 400, 500, 600, 1000, 1500, 2000, 2500};
    std::vector<int> shifts;
    for (int hz = 300; hz <= 1000; hz += 50) shifts.push_back(hz);
    return {{"low cut", kSsb, FilterHandle::LowCut, &FilterReadings::sl, numbers(12)},
            {"high cut", kSsb, FilterHandle::HighCut, &FilterReadings::sh, numbers(14)},
            {"AM low cut", am, FilterHandle::LowCut, &FilterReadings::sl, numbers(4)},
            {"AM high cut", am, FilterHandle::HighCut, &FilterReadings::sh, numbers(4)},
            {"FM high cut", fm, FilterHandle::HighCut, &FilterReadings::sh, numbers(14)},
            {"SSB width", width_shift, FilterHandle::Width, &FilterReadings::sl, numbers(14)},
            {"SSB shift", width_shift, FilterHandle::Shift, &FilterReadings::sh, numbers(14)},
            {"CW width", kCw, FilterHandle::Width, &FilterReadings::fw_hz, widths},
            {"CW shift", kCw, FilterHandle::Shift, &FilterReadings::shift_hz, shifts},
            {"FSK width", fsk, FilterHandle::Width, &FilterReadings::fw_hz, {250, 500, 1000, 1500}}};
}

// From every step a slow finger that starts on the line comes to every other one before the edge of the screen, and
// each step lasts long enough to stop there
void check_every_step(Bench &bench) {
    Faults skipped{"a step cannot be chosen"}, short_ones{"a step lasts less than 11"};
    float least = kWidth;
    for (const Form form : {Form::Filter, Form::Knob}) {
        for (const Table &table : tables()) {
            for (size_t start = 0; start < table.steps.size(); start++) {
                for (const int way : {-1, 1}) {
                    bench.open(form, with(table.readings, table.field, table.steps[start]));
                    const auto layout = LargeFilterLayout::of(bench.data());
                    const float from = table.handle == FilterHandle::LowCut  ? layout.low
                                       : table.handle == FilterHandle::Shift ? handle_x(bench, table.handle)
                                                                             : layout.high;
                    size_t step = start;
                    float since = from;
                    finger(true, {from, kRulerY}, 20);
                    for (float x = from; x >= 0 && x < kWidth; x += way) {
                        finger(true, {x, kRulerY}, 20);
                        const int now = bench.editor.shown().*table.field;
                        if (now == table.steps[step]) continue;
                        const std::string where = std::string(table.what) + " in form " + std::to_string(static_cast<int>(form)) + " from step " +
                                                  std::to_string(start) + ", after step " + std::to_string(step);
                        if (step + way >= table.steps.size() || now != table.steps[step + way]) {
                            skipped.add(where);
                            break;
                        }
                        if (step != start) {
                            least = std::min(least, std::abs(x - since));
                            if (std::abs(x - since) < 10.5f) short_ones.add(where);
                        }
                        step += way;
                        since = x;
                    }
                    if (step != (way < 0 ? 0 : table.steps.size() - 1)) {
                        skipped.add(std::string(table.what) + " in form " + std::to_string(static_cast<int>(form)) + " from step " +
                                    std::to_string(start) + ", ends at step " + std::to_string(step));
                    }
                    finger(false, {from, kRulerY}, 20);
                }
            }
        }
    }
    std::printf("every step lasts %.0f or more\n", least);
}

// A finger is never quite still
void check_shaking(Bench &bench) {
    bench.open(Form::Filter, kSsb);
    const Point at = {LargeFilterLayout::of(bench.data()).low, kRulerY};
    finger(true, at);
    for (float x = at.x; x < at.x + 40; x += 0.7f) {
        finger(true, {x, at.y}, 20);
        int changes = 0, last = bench.data().low_hz;
        for (int i = 0; i < 12; i++) {
            finger(true, {x + (i % 2 ? 1.0f : -1.0f), at.y}, 20);
            changes += bench.data().low_hz != last;
            last = bench.data().low_hz;
        }
        if (changes > 1) {
            check(false, "a shaking finger switches the filter " + std::to_string(changes) + " times");
            break;
        }
    }
    finger(false, at, 600);
}

// Filter B or another mode has its own edges. The finger must not write into them until it is put down again
void check_other_filter(Bench &bench) {
    FilterReadings filter_b = kSsb, data = kSsb, lsb = kSsb, am = kSsb;
    filter_b.filter = 2;
    data.data = true;
    lsb.cat_mode = 1;
    am.cat_mode = 5;
    am.sh = 1;
    for (FilterReadings next : {filter_b, data, lsb, am}) {
        next.sl = 0;
        bench.open(Form::Filter, kSsb);
        const Point at = {LargeFilterLayout::of(bench.data()).low, kRulerY};
        finger(true, at);
        slide(at, at.x + 30);
        sim_run(700);
        bench.commands();
        bench.tell(next);
        slide({at.x + 30, at.y}, at.x + 60);
        finger(false, {at.x + 60, at.y}, 1000);
        const std::string sent = bench.commands();
        check(sent.empty() && bench.data().low_hz == 0, "a finger that was on another filter sends " + sent);
    }
}

// The form for a knob comes without a touch, over keys that a finger may be on its way to
void check_knob_opens(Bench &bench) {
    const auto open_knob = [&](bool open) {
        bench.form = open ? Form::Knob : Form::Closed;
        bench.show();
        sim_run(20);
    };
    bench.open(Form::Closed, kSsb);
    show(bench.main, "SSB_receive");
    open_knob(true);
    const Point high = {LargeFilterLayout::of(bench.data()).high, kRulerY};
    check(tap(high).empty(), "a handle answers just after the form for a knob opened: " + s_pressed);
    sim_run(400);
    check(tap(high) == "hold release ", "a handle does not answer later: " + s_pressed);
    open_knob(false);
    const Point key = {main_layout::column_x(0) + 40, 400};
    check(tap(key).empty(), "a key answers just after the form for a knob closed: " + s_pressed);
    sim_run(400);
    check(!tap(key).empty(), "a key does not answer later");
}

void check_drags(Bench &bench) {
    const auto expect = [&](const char *what, FilterControl control, int value, const std::string &end) {
        sim_run(500);
        const std::string sent = bench.commands();
        check(radio::value_of(bench.editor.shown(), command_of(filter_kind(bench.editor.shown()), control)) == value,
              std::string(what) + ": wrong value shown");
        check(sent.size() >= end.size() && sent.compare(sent.size() - end.size(), end.size(), end) == 0, std::string(what) + ": sent " + sent);
        check(std::count(sent.begin(), sent.end(), ';') <= 5, std::string(what) + ": too many commands: " + sent);
    };
    bench.open(Form::Filter, kSsb);
    pull(bench, FilterHandle::LowCut, 310);
    expect("low cut", FilterControl::LowCut, 6, "SL06;SL;");
    bench.open(Form::Filter, kSsb);
    pull(bench, FilterHandle::HighCut, -600);
    expect("high cut", FilterControl::HighCut, 6, "SH06;SH;");
    bench.open(Form::Knob, kSsb);
    pull(bench, FilterHandle::LowCut, 100);
    expect("low cut in the form for a knob", FilterControl::LowCut, 4, "SL04;SL;");
    bench.open(Form::Filter, kCw);
    pull(bench, FilterHandle::Width, 52);
    expect("CW width at the right", FilterControl::Width, 600, "FW0600;FW;");
    bench.open(Form::Filter, kCw);
    pull(bench, FilterHandle::Width, 100, false);
    expect("CW width at the left", FilterControl::Width, 300, "FW0300;FW;");
    bench.open(Form::Filter, kCw);
    pull(bench, FilterHandle::Shift, 105);
    expect("CW shift", FilterControl::Shift, 800, "IS 0800;IS;");
    bench.open(Form::Notch, with(kSsb, &FilterReadings::notch, 2));
    pull(bench, FilterHandle::Notch, 225);
    expect("notch", FilterControl::Notch, 50, "BP050;BP;");

    FilterReadings r = kSsb;
    r.width_shift = true;
    r.sl = 10;
    bench.open(Form::Filter, r);
    pull(bench, FilterHandle::Shift, -260);
    expect("SSB shift", FilterControl::Shift, 6, "SH06;SH;");
}

void check_touch_alone(Bench &bench) {
    for (const FilterHandle handle : {FilterHandle::LowCut, FilterHandle::HighCut}) {
        bench.open(Form::Filter, kSsb);
        const Point at = {handle_x(bench, handle), kRulerY};
        finger(true, at);
        finger(true, {at.x + 2, at.y});
        finger(true, {at.x - 2, at.y});
        finger(false, at);
        sim_run(1000);
        check(bench.editor.shown() == kSsb && bench.commands().empty(), "a touch alone changes the filter");
        check(s_pressed == "hold release ", "a touch alone gives " + s_pressed);
    }
}

void check_radio_during_drag(Bench &bench) {
    bench.open(Form::Filter, kSsb);
    const Point at = {handle_x(bench, FilterHandle::LowCut), kRulerY};
    finger(true, at);
    slide(at, at.x + 300 * units_per_hz(bench));
    const float held = LargeFilterLayout::of(bench.data()).low;
    for (const int sl : {0, 9, 3}) {
        bench.tell(with(kSsb, &FilterReadings::sl, sl));
        sim_run(100);
        check(LargeFilterLayout::of(bench.data()).low == held, "a value of the radio moves the handle under the finger");
    }
    finger(false, at);
    sim_run(400);
    bench.tell(with(kSsb, &FilterReadings::sl, 5));
    check(bench.data().low_hz == 400, "the answer of the radio is not shown afterwards");
}

// The ruler gets wider when the filter does not fit any more. The value stays under the finger
void check_wider_ruler(Bench &bench) {
    bench.open(Form::Filter, kCw);
    const Point at = {handle_x(bench, FilterHandle::Width), kRulerY};
    finger(true, at);
    int last = 500;
    for (float x = at.x; x < at.x + 400; x += 4) {
        finger(true, {x, at.y}, 20);
        check(bench.data().width_hz >= last && bench.data().width_hz <= last + 500, "the width jumps while it is pulled");
        last = bench.data().width_hz;
    }
    check(last == 2500, "the widest filter is out of reach: " + std::to_string(last));
    check(bench.data().ruler.to_hz > 1450, "the ruler does not get wider");
    finger(false, at);
}

void check_keys(Bench &bench) {
    const struct {
        Form form;
        Point at;
        const char *answer;
    } kKeys[] = {
        {Form::Filter, {5, kBottomRowY + 45}, "A "},      {Form::Filter, {45, 475}, "A "},
        {Form::Filter, {110, kBottomRowY + 72}, "B "},    {Form::Notch, {50, kBottomRowY + 30}, "OFF "},
        {Form::Notch, {125, kBottomRowY + 30}, "AUTO "},  {Form::Notch, {50, kBottomRowY + 85}, "MAN "},
        {Form::Notch, {125, kBottomRowY + 85}, "WIDE "},  {Form::Notch, {200, kBottomRowY + 10}, "- "},
        {Form::Notch, {kWidth - 160, 470}, "+ "},         {Form::Filter, kClose, "CLOSE "},
        {Form::Notch, kClose, "CLOSE "},
    };
    const FilterReadings notched = with(kSsb, &FilterReadings::notch, 2);
    for (const auto &key : kKeys) {
        bench.open(key.form, notched);
        check(tap(key.at) == key.answer, std::string(key.answer) + "gives " + s_pressed);

        // Not from a finger that slides onto it, and not within 400 ms after opening
        s_pressed.clear();
        const Point start = {kWidth / 2, 380};
        finger(true, start);
        slide(start, key.at.x);
        finger(true, key.at);
        finger(false, key.at);
        check(s_pressed.find(key.answer) == std::string::npos, std::string(key.answer) + "answers to a finger that slides onto it");
        bench.main.ignore_strip_touch();
        check(tap(key.at).empty(), std::string(key.answer) + "answers while touch is ignored");
        sim_run(400);
        check(tap(key.at) == key.answer, std::string(key.answer) + "does not answer afterwards");
    }
    bench.open(Form::Filter, kSsb);
    bench.main.ignore_strip_touch();
    check(tap({handle_x(bench, FilterHandle::LowCut), kRulerY}).empty(), "a handle answers while touch is ignored");

    // − and + mean nothing without a manual notch
    for (const int notch : {-1, 0, 1}) {
        bench.open(Form::Notch, with(kSsb, &FilterReadings::notch, notch));
        for (const float x : {200.0f, kWidth - 160, kWidth / 2}) check(tap({x, kRulerY}).empty(), "the notch can be moved while it is off");
    }
    bench.open(Form::Notch, with(kCw, &FilterReadings::notch, 0));
    check(tap({125, kBottomRowY + 30}) == "AUTO ", "AUTO in CW must answer, to say why");
}

void check_held_key(Bench &bench) {
    bench.open(Form::Notch, with(kSsb, &FilterReadings::notch, 2));
    finger(true, {kWidth - 160, kRulerY}, 450 + 90 * 10 + 45);
    finger(false, {kWidth - 160, kRulerY}, 600);
    check(bench.editor.shown().notch_position == 40 + 12, "held for 1.4 s, + gives " + std::to_string(bench.editor.shown().notch_position));
    const std::string sent = bench.commands();
    check(sent.ends_with("BP052;BP;") && std::count(sent.begin(), sent.end(), ';') <= 16, "a held + sends " + sent);
}

// The strip closes under the finger
void check_closing(Bench &bench) {
    bench.open(Form::Filter, kSsb);
    const Point at = {handle_x(bench, FilterHandle::LowCut), kRulerY};
    finger(true, at);
    slide(at, at.x + 40);
    bench.form = Form::Closed;
    bench.main.show_strip({});
    bench.show();
    check(s_pressed == "hold release ", "closing does not end the pull: " + s_pressed);
    const auto shown = bench.editor.shown();
    slide(at, at.x + 90);
    finger(false, at);
    check(bench.editor.shown() == shown, "a finger pulls a handle that is gone");

    bench.open(Form::Notch, with(kSsb, &FilterReadings::notch, 2));
    finger(true, {200, kRulerY}, 600);
    bench.form = Form::Closed;
    bench.main.show_strip({});
    bench.show();
    s_pressed.clear();
    sim_run(1000);
    finger(false, {200, kRulerY});
    check(s_pressed.empty(), "a held key goes on after the strip closed");

    // Another mode under the finger
    bench.open(Form::Filter, kSsb);
    finger(true, at);
    bench.tell(kCw);
    slide(at, at.x + 90);
    check(s_pressed == "hold release ", "another mode does not end the pull");
    finger(false, at);
    check(bench.editor.idle(), "a pull of another mode changes something");
}

}  // namespace

int main() {
    start_counted_display();
    {
        Bench bench;
        check_zones(bench);
        check_lines(bench);
        check_mirrored();
        check_lines(bench, true);
        check_notch_place(bench);
        check_every_step(bench);
        check_shaking(bench);
        check_other_filter(bench);
        check_knob_opens(bench);
        check_drags(bench);
        check_touch_alone(bench);
        check_radio_during_drag(bench);
        check_wider_ruler(bench);
        check_keys(bench);
        check_held_key(bench);
        check_closing(bench);
    }
    std::printf(s_failures == 0 ? "OK\n" : "%d failures\n", s_failures);
    return s_failures == 0 ? 0 : 1;
}
