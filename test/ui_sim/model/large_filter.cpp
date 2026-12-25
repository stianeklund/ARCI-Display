// What the large filter draws for one step, that every change gives the same picture as a complete redraw, and that nothing
// stands on top of something else.
#include "model/large_filter_bench.h"

namespace {

// ---- Drawing

constexpr unsigned kMostPixels = kWide ? 55'000 : 20'000, kMostAreas = 9;

void check_step(Bench &bench, const char *what, Form form, const FilterReadings &from, const FilterReadings &to, FilterControl control) {
    bench.open(form, from, control);
    sim_refresh_us();
    sim_reset_stats();
    bench.tell(to);
    const std::vector<uint16_t> before = picture();
    sim_refresh_us();
    const unsigned pixels = static_cast<unsigned>(sim_stats.pixels), areas = sim_stats.areas;
    std::printf("%-34s %6u pixels %2u areas\n", what, pixels, areas);
    check(pixels < kMostPixels && areas <= kMostAreas, std::string(what) + " draws too much");
    const std::vector<uint16_t> after = picture();
    check(after != before, std::string(what) + " draws nothing");
    lv_obj_invalidate(bench.screen);
    sim_refresh_us();
    check(picture() == after, std::string(what) + " leaves something behind");

    s_invalidated.clear();
    bench.tell(to);
    check(s_invalidated.empty(), std::string(what) + ": equal data is drawn again");
}

void check_steps(Bench &bench) {
    using Field = FilterReadings;
    const FilterReadings width_shift = [] {
        FilterReadings r = kSsb;
        r.width_shift = true;
        r.sl = 10;
        r.sh = 5;
        return r;
    }();
    const FilterReadings notched = with(kSsb, &Field::notch, 2);
    const FilterReadings cw_notched = with(kCw, &Field::notch, 2);
    check_step(bench, "low cut 200 to 300 Hz", Form::Filter, kSsb, with(kSsb, &Field::sl, 4), FilterControl::LowCut);
    check_step(bench, "high cut 2800 to 3000 Hz", Form::Filter, kSsb, with(kSsb, &Field::sh, 10), FilterControl::HighCut);
    check_step(bench, "low cut by knob", Form::Knob, kSsb, with(kSsb, &Field::sl, 4), FilterControl::LowCut);
    check_step(bench, "high cut by knob", Form::Knob, kSsb, with(kSsb, &Field::sh, 10), FilterControl::HighCut);
    check_step(bench, "SSB width 1000 to 1500 Hz", Form::Filter, width_shift, with(width_shift, &Field::sl, 11), FilterControl::Width);
    check_step(bench, "SSB shift 1500 to 1600 Hz", Form::Filter, width_shift, with(width_shift, &Field::sh, 6), FilterControl::Shift);
    check_step(bench, "CW width 500 to 600 Hz", Form::Filter, kCw, with(kCw, &Field::fw_hz, 600), FilterControl::Width);
    check_step(bench, "CW width by knob", Form::Knob, kCw, with(kCw, &Field::fw_hz, 600), FilterControl::Width);
    check_step(bench, "CW shift 700 to 750 Hz", Form::Filter, kCw, with(kCw, &Field::shift_hz, 750), FilterControl::Shift);
    check_step(bench, "notch one position", Form::Notch, notched, with(notched, &Field::notch_position, 41), FilterControl::Notch);
    check_step(bench, "notch five positions", Form::Notch, notched, with(notched, &Field::notch_position, 45), FilterControl::Notch);
    check_step(bench, "notch in the filter strip", Form::Filter, notched, with(notched, &Field::notch_position, 43), FilterControl::Notch);
    check_step(bench, "notch in CW", Form::Notch, with(cw_notched, &Field::notch_position, 24), with(cw_notched, &Field::notch_position, 25),
               FilterControl::Notch);
    check_step(bench, "notch by knob", Form::Knob, notched, with(notched, &Field::notch_position, 43), FilterControl::Notch);

    // A finger that lands makes its handle amber
    bench.open(Form::Filter, kCw);
    sim_refresh_us();
    sim_reset_stats();
    bench.hold(FilterHandle::Width);
    sim_refresh_us();
    std::printf("%-34s %6u pixels %2u areas\n", "a finger on the CW width", static_cast<unsigned>(sim_stats.pixels), sim_stats.areas);
    check(sim_stats.pixels < kMostPixels && sim_stats.areas <= kMostAreas, "a finger that lands draws too much");
}

// A ruler that changes is drawn once. That must not take the keys and the name with it
void check_new_ruler(Bench &bench) {
    const struct {
        const char *what;
        Form form;
        FilterReadings from, to;
    } kRulers[] = {
        {"high cut 3400 to 4000 Hz", Form::Filter, with(kSsb, &FilterReadings::sh, 11), with(kSsb, &FilterReadings::sh, 12)},
        {"high cut 3400 to 4000 Hz, knob", Form::Knob, with(kSsb, &FilterReadings::sh, 11), with(kSsb, &FilterReadings::sh, 12)},
        {"CW width 1500 to 2000 Hz", Form::Filter, with(kCw, &FilterReadings::fw_hz, 1500), with(kCw, &FilterReadings::fw_hz, 2000)},
    };
    constexpr unsigned kMost = kWide ? 130'000 : 55'000;  // Not a step under the finger, but once when the filter does not fit
    for (const auto &one : kRulers) {
        bench.open(one.form, one.from);
        sim_refresh_us();
        sim_reset_stats();
        bench.tell(one.to);
        sim_refresh_us();
        const unsigned pixels = static_cast<unsigned>(sim_stats.pixels);
        std::printf("%-34s %6u pixels %2u areas\n", one.what, pixels, sim_stats.areas);
        check(pixels < kMost, std::string(one.what) + " draws too much for a new ruler");
        const std::vector<uint16_t> after = picture();
        lv_obj_invalidate(bench.screen);
        sim_refresh_us();
        check(picture() == after, std::string(one.what) + " leaves something behind");
    }
}

// No text stands on another text or on a line, and none reaches the keys or CLOSE
void check_texts() {
    using Layout = LargeFilterLayout;
    const auto ink = [](const Layout::Label &label) {  // The letters are not as high as their line
        const Rect area = label.area();
        return Rect{area.x + 2, label.y - 6, area.w - 4, 12};
    };
    const auto meet = [](const Rect &a, const Rect &b) {
        return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
    };
    Faults texts{"a text stands on another text"}, lines{"a line goes through a text"}, outside{"a text stands on a key"};
    int layouts = 0;
    for (const Form form : {Form::Filter, Form::Knob, Form::Notch}) {
        for_each_filter([&](const FilterReadings &r) {
            radio::FilterEditor editor;
            editor.set_radio(r);
            const auto at = Layout::of(large_filter_data(editor, form, {}, true));
            const float from = form == Form::Notch ? 228 : 0, to = form == Form::Notch ? kWidth - 188 : form == Form::Filter ? kWidth - 113 : kWidth;
            for (size_t i = 0; i < at.labels.size(); i++) {
                if (at.labels[i].text[0] == 0) continue;
                const Rect text = ink(at.labels[i]);
                if (text.x < from || text.x + text.w > to) outside.add(name_of(form, r));
                for (size_t j = i + 1; j < at.labels.size(); j++) {
                    if (at.labels[j].text[0] != 0 && meet(text, ink(at.labels[j]))) texts.add(name_of(form, r));
                }
                for (const Layout::Line &line : at.lines) {
                    if (line.shown && meet(text, {line.x - 1, line.top, 2, Layout::kBaseY - line.top})) lines.add(name_of(form, r));
                }
            }
            layouts++;
        });
    }
    std::printf("%d layouts, no text on a text, a line or a key\n", layouts);
}

// Every edge, shift and notch, filled and as an outline, after a change and after a complete redraw
void check_pictures(Bench &bench) {
    std::vector<FilterReadings> all = {{}, kSsb, with(kSsb, &FilterReadings::sl, -1)};
    for (const int mode : {2, 3, 4, 5, 6}) {
        for (const bool width_shift : {false, true}) {
            for (int i = 0; i < 14; i += 1 + (mode != 2)) {
                FilterReadings r = mode == 3 ? kCw : kSsb;
                r.cat_mode = mode;
                r.width_shift = width_shift;
                r.sl = i;
                r.sh = (i * 5 + 3) % 14;
                r.fw_hz = std::array{50, 2500, 300, 1500, 80, 1000, 250}[i % 7];
                r.shift_hz = 300 + (i * 350) % 750;
                r.notch = i % 4;
                r.notch_position = i * 9;
                all.push_back(r);
            }
        }
    }
    int pictures = 0;
    for (const Form form : {Form::Filter, Form::Notch, Form::Knob}) {
        for (const bool solid : {true, false}) {
            bench.solid = solid;
            bench.open(form, all[0]);
            for (size_t i = 0; i < all.size(); i++) {
                bench.active = i % 6 == 5 ? std::nullopt : std::optional(static_cast<FilterControl>(i % 6));
                bench.tell(all[i]);
                sim_refresh_us();
                const std::vector<uint16_t> after = picture();
                lv_obj_invalidate(bench.screen);
                sim_refresh_us();
                if (picture() != after) {
                    check(false, "change " + std::to_string(i) + " in form " + std::to_string(static_cast<int>(form)) + " leaves something behind");
                    return;
                }
                pictures++;
            }
        }
    }
    bench.solid = true;
    std::printf("%d changes give the picture of a complete redraw\n", pictures);
}

}  // namespace

int main() {
    start_counted_display();
    {
        Bench bench;
        check_steps(bench);
        check_new_ruler(bench);
        check_texts();
        check_pictures(bench);
    }
    std::printf(s_failures == 0 ? "OK\n" : "%d failures\n", s_failures);
    return s_failures == 0 ? 0 : 1;
}
