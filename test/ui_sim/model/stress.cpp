// Random messages of the radio, fingers, knob clicks, choices of the user and lost links on the main screen, through the
// real CAT parser. The same seed gives the same run:
//   stress_<size> <seed> <steps>
#include <cstdlib>
#include <random>

#include "cat_parser.h"
#include "model/growth.h"
#include "model/made_up_sound_scope.h"
#include "model/main_view_bench.h"
#include "remote/remote_client.h"

namespace {

constexpr int kStepsPerCheck = 100;

std::mt19937 s_random;
bool s_link = true;  // ARCI sends something all the time
int s_step = 0;
int s_drawn_into = 0;
std::string s_last;  // The last steps, for the report
ui::RemoteStatus s_remote = {.state = ui::RemoteState::Connected};
lv_subject_t s_remote_subject;

int number(int from, int to) { return from + static_cast<int>(s_random() % static_cast<uint32_t>(to - from + 1)); }
template <typename T, size_t N>
const T &one_of(const T (&all)[N]) { return all[number(0, N - 1)]; }

void note(const std::string &what) {
    s_last += "  " + std::to_string(s_step) + ": " + what + "\n";
    if (s_last.size() > 1500) s_last.erase(0, s_last.find('\n') + 1);
}

std::string digits(int value, int count) {
    char text[16];
    std::snprintf(text, sizeof text, "%0*d", count, value);
    return text;
}

std::string message() {
    static constexpr int kBands[] = {1'800'000, 3'500'000, 7'000'000, 14'000'000, 21'000'000, 28'000'000, 50'000'000};
    const std::string hz = digits(number(0, 9) == 0 ? number(0, 60'000'000) : one_of(kBands) + number(0, 200'000), 11);
    // Name, digits and highest value of the simple ones
    struct Simple { const char *name; int count, highest; };
    static constexpr Simple kSimple[] = {
        {"MD", 1, 9}, {"SH", 2, 13}, {"SL", 2, 13}, {"FW", 4, 9999}, {"IS ", 4, 1000}, {"NB", 1, 3}, {"NR", 1, 2}, {"NT", 2, 21},
        {"GC", 1, 2}, {"PA", 2, 11}, {"RA", 4, 100}, {"AG0", 3, 255}, {"RG", 3, 255}, {"AC", 3, 111}, {"FL", 1, 2}, {"PR", 1, 1},
        {"VX", 1, 1}, {"LK", 2, 11}, {"RT", 1, 1}, {"XT", 1, 1}, {"DA", 1, 1}, {"FR", 1, 3}, {"FT", 1, 3}, {"TS", 1, 1},
        {"AN", 3, 299}, {"KS", 3, 60}, {"PC", 3, 100}, {"BP", 3, 127}, {"SP", 1, 1}, {"TX", 1, 2}};
    switch (number(0, 7)) {
        case 0: return "FA" + hz + ";";
        case 1: return "FB" + hz + ";";
        case 2: return "SM0" + digits(number(0, 30), 4) + ";";
        case 3: return "RM" + digits(number(1, 3), 1) + digits(number(0, 30), 4) + ";";
        case 4: return "RX0;";
        case 5: {
            const std::string offset = (number(0, 1) ? " " : "-") + digits(number(0, 9999), 4);
            return "IF" + hz + "     " + offset + digits(number(0, 11), 2) + "000" + digits(number(0, 1), 1) +
                   digits(number(1, 9), 1) + digits(number(0, 1), 1) + "0" + digits(number(0, 1), 1) + "0000;";
        }
        default: {
            const Simple &simple = one_of(kSimple);
            return simple.name + digits(number(0, simple.highest), simple.count) + ";";
        }
    }
}

void broken(std::string &text) {
    switch (number(0, 3)) {
        case 0: text.resize(static_cast<size_t>(number(0, static_cast<int>(text.size())))); break;
        case 1: text[static_cast<size_t>(number(0, static_cast<int>(text.size()) - 1))] = static_cast<char>(number(1, 255)); break;
        case 2: text += message(); break;
        default: text.insert(static_cast<size_t>(number(0, static_cast<int>(text.size()))), std::string(number(1, 60), '9')); break;
    }
}

// As read_uart() passes it on, which cuts it at 103 characters
void receive(std::string text) {
    note(text);
    parse_cat_command(text.substr(0, 103).c_str());
}

void choice() {
    struct Choice { lv_subject_t *subject; int highest; };
    static const Choice kChoices[] = {
        {&radio_meters_at_top_subject, 1}, {&radio_key_names_shown_subject, 3}, {&radio_waterfall_subject, 2},
        {&radio_deck_size_subject, 1}, {&radio_second_vfo_shown_subject, 1}, {&radio_antenna_touch_subject, 1},
        {&radio_solid_filter_graph_subject, 1}, {&radio_tx_wave_subject, 1},
        {&radio_beside_filter_subject, 1}};
    const Choice &made = one_of(kChoices);
    const int value = number(0, made.highest);
    note("choice " + std::to_string(&made - kChoices) + " = " + std::to_string(value));
    set(*made.subject, value);
}

void step() {
    static ui::Point at = {};
    static bool down = false;
    const int kind = number(0, 99);
    if (kind < 60) {
        for (int i = number(0, 9) == 0 ? 40 : 1; i > 0; i--) {  // Now and then a burst
            std::string text = message();
            if (number(0, 19) == 0) broken(text);
            receive(text);
        }
    } else if (kind < 88) {
        if (!down || number(0, 2) == 0) {
            down = !down;
            if (down) at = {static_cast<float>(number(0, static_cast<int>(ui::kWidth) - 1)), static_cast<float>(number(0, 479))};
        } else {
            at.x = std::clamp(at.x + static_cast<float>(number(-80, 80)), 0.0f, ui::kWidth - 1.0f);
        }
        note((down ? "finger at " : "finger up at ") + std::to_string(static_cast<int>(at.x)) + "," + std::to_string(static_cast<int>(at.y)));
        sim_touch(down, px(at.x), px(at.y));
    } else if (kind < 94) {
        receive(one_of({"UIKNW+1;", "UIKNW-1;", "UIKNS+1;", "UIKNS-3;", "UIKNP;", "UIKNH;"}));
    } else if (kind < 98) {
        lv_timer_set_period(lv_display_get_refr_timer(lv_display_get_default()), number(5, 100));  // A busy board draws late
        choice();
    } else if (kind == 98 && number(0, 3) == 0) {
        receive("PS0;");
    } else if (kind == 98) {
        receive("PS1;");
        s_link = !s_link;
        note(s_link ? "link back" : "link lost");
    } else {
        s_remote = {.state = number(0, 2) == 0 ? ui::RemoteState::Off : ui::RemoteState::Connected};
        note("call " + std::to_string(static_cast<int>(s_remote.state)));
        lv_subject_notify(&s_remote_subject);
    }
    sim_run(static_cast<uint32_t>(number(0, 9) == 0 ? 400 : number(1, 40)));
}

// What is on the screen must be what a whole new drawing gives
void check_drawn() {
    sim_refresh_us();
    const auto shown = picture();
    lv_obj_invalidate(s_screen);
    sim_refresh_us();
    const auto wanted = picture();
    int wrong = 0, left = 0, top = 0;
    for (int y = 0; y < ui::kScreenHeightPx; y++) {
        for (int x = 0; x < ui::kScreenWidthPx; x++) {
            const size_t i = static_cast<size_t>(y) * ui::kScreenWidthPx + x;
            if (shown[i] == wanted[i]) continue;
            if (wrong++ == 0) left = x, top = y;
        }
    }
    check(wrong == 0, std::to_string(wrong) + " pixels are old, the first at " + std::to_string(left) + "," + std::to_string(top));
}

// Everything as at the start, so that the memory can be compared
void rest() {
    sim_touch(false, 0, 0);
    s_link = true;
    s_remote = {.state = ui::RemoteState::Connected};
    lv_subject_notify(&s_remote_subject);
    for (lv_subject_t *subject : {&radio_meters_at_top_subject, &radio_key_names_shown_subject, &radio_waterfall_subject}) set(*subject, 0);
    for (const char *text : {"PS1;", "RX0;", "MD2;", "LK00;", "FR0;", "FT0;"}) parse_cat_command(text);
    sim_run(6000);
    for (std::string *kept : {&s_sent, &s_knob_told, &s_macros_asked}) *kept = {};  // Of the test, not of the screen
}

}  // namespace

int main(int count, char **arguments) {
    const int seed = count > 1 ? std::atoi(arguments[1]) : 1, steps = count > 2 ? std::atoi(arguments[2]) : 4000;
    s_random.seed(static_cast<uint32_t>(seed));
    lv_subject_init_pointer(&s_remote_subject, &s_remote);
    start();
    lv_timer_create([](lv_timer_t *) { if (s_link) parse_cat_command("ID021;"); }, 100, nullptr);
    lv_display_add_event_cb(
        lv_display_get_default(),
        [](lv_event_t *event) {
            const auto &sent = *static_cast<const lv_area_t *>(lv_event_get_param(event));
            const sound_scope::Area &area = scope.place.area;
            s_drawn_into += scope.drawing && sent.x2 >= area.left && sent.x1 < area.left + area.width && sent.y2 >= area.top &&
                            sent.y1 < area.top + area.height - scope.look.covered_rows;
        },
        LV_EVENT_FLUSH_START, nullptr);
    antenna(1);
    rest();
    size_t heap = 0;
    int timers = 0;
    while (s_step < steps && s_failures == 0) {
        for (int i = 0; i < kStepsPerCheck; i++, s_step++) step();
        check_drawn();
        check(s_drawn_into == 0, "LVGL drew into the picture of the sound");
        check(scope.ticks_not_open == 0, "the picture of the sound was ticked while not open");
        if (s_step % (steps / 4) != 0) continue;
        rest();
        if (heap == 0) {  // The first part fills what is kept
            heap = heap_used(), timers = timer_count();
            continue;
        }
        check(timer_count() <= timers, "timers: " + std::to_string(timer_count()) + ", not " + std::to_string(timers));
        check(heap_used() < heap + 16384, "the heap grew by " + std::to_string(heap_used() - heap) + " bytes");
    }
    if (s_failures == 0) {
        std::printf("all good: %d steps, seed %d\n", s_step, seed);
        return 0;
    }
    sim_save_png("stress.png");
    std::printf("seed %d, after step %d. The last steps:\n%s", seed, s_step, s_last.c_str());
    return 1;
}

void remote_observe(lv_observer_cb_t callback, lv_obj_t *owner) {
    lv_subject_add_observer_obj(&s_remote_subject, callback, owner, nullptr);
}
ui::RemoteStatus remote_status() { return s_remote; }
void remote_follow_arci(bool, bool) {}
void remote_listen(uint16_t, uint16_t) {}
void remote_listen_off() {}
bool radio_subject_set_int_async(lv_subject_t *subject, int32_t value) {
    lv_subject_set_int(subject, value);
    return true;
}
bool radio_subject_set_pointer_async_wait(lv_subject_t *subject, const void *data, size_t size, uint32_t) {
    return radio_subject_set_pointer_async(subject, data, size);
}
bool uart_is_ready(void) { return true; }
void cat_polling_update_ai_mode(cat_ai_mode_t) {}
esp_err_t cat_polling_request_memory_channel(uint16_t) { return ESP_OK; }
