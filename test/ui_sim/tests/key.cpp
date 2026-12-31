// How a key breaks a text that is too wide, and that it stops repeating when it disappears under the finger.
#include <cstdio>

#include "screen.h"
#include "widgets/key.h"
#include "widgets/text_part.h"

namespace {
using namespace ui;

constexpr float kKeyWidth = 112, kX = 300, kY = 200;
int s_failures = 0;

void check(bool good, const char *what) {
    if (good) return;
    std::printf("FAILED: %s\n", what);
    s_failures++;
}

// A key looks like a filled rectangle with these one or two lines
void check_lines(const char *text, float height, const char *first, const char *second) {
    lv_obj_t *screen = create_screen();
    lv_screen_load(screen);
    std::vector<uint16_t> shown;
    {
        Key key;
        key.create(screen, {kX, kY, kKeyWidth, height});
        key.set_text(text);
        sim_refresh_us();
        shown = picture();
    }
    lv_obj_t *face = create_panel(screen, {kX, kY, kKeyWidth, height}, color::kKey);
    const float x = kX + kKeyWidth / 2, y = kY + height / 2, apart = second != nullptr ? 10 : 0;
    const TextStyle style = {.size = TextSize::k16, .color = color::kValue, .align = Align::Center, .weight = Weight::Wide};
    TextPart lines[2];
    lines[0].create(face, x, y - apart, kKeyWidth, style, first);
    if (second != nullptr) lines[1].create(face, x, y + apart, kKeyWidth, style, second);
    sim_refresh_us();
    check(shown == picture(), text);
}

// A text longer than a part keeps is cut. Set again it changes nothing and draws nothing
void check_equal_long_text() {
    lv_obj_t *screen = create_screen();
    lv_screen_load(screen);
    const TextStyle style = {.size = TextSize::k16, .color = color::kValue};
    for (const char *text : {"A NAME OF JUST 24 BYTES.", "A NAME THAT IS FAR LONGER THAN A PART KEEPS"}) {
        TextPart part;
        part.create(screen, kX, kY, 400, style, text);
        sim_refresh_us();
        sim_reset_stats();
        part.set(text);
        sim_refresh_us();
        check(sim_stats.pixels == 0, "an equal long text is drawn again");
    }
}

void touch(bool down) {
    sim_touch(down, px(kX + kKeyWidth / 2), px(kY + 28));
    sim_run(60);
}

template <typename Disappear>
void check_stops(const char *what, Disappear disappear) {
    lv_obj_t *screen = create_screen();
    lv_screen_load(screen);
    lv_obj_t *panel = create_panel(screen, {0, 0, kWidth, kHeight}, color::kPanel);
    int runs = 0;
    Key key;
    key.create(panel, {kX, kY, kKeyWidth, 56});
    key.set_repeating_action({[](void *count) { ++*static_cast<int *>(count); }, &runs});
    touch(true);
    sim_run(600);
    check(runs >= 2, "a held key must repeat");
    runs = 0;
    disappear(panel);
    sim_run(1000);
    check(runs == 0, what);
    touch(false);
}
}  // namespace

int main() {
    start_display();
    check_lines("SCREEN BRIGHTNESS", 56, "SCREEN", "BRIGHTNESS");
    check_lines("ON A B BRIGHTNESS", 56, "ON A B", "BRIGHTNESS");
    char cut[48];
    fit_text("SCREENBRIGHTNESSLEVEL", kKeyWidth - Key::kTextMargin, TextSize::k16, cut, sizeof cut, Weight::Wide);
    check_lines("SCREENBRIGHTNESSLEVEL", 56, cut, nullptr);
    fit_text("SCREEN BRIGHTNESS", kKeyWidth - Key::kTextMargin, TextSize::k16, cut, sizeof cut, Weight::Wide);
    check_lines("SCREEN BRIGHTNESS", 48, cut, nullptr);

    check_stops("a key repeats after its container was hidden", [](lv_obj_t *panel) { lv_obj_set_hidden(panel, true); });
    check_stops("a key repeats after another screen was opened", [](lv_obj_t *) { lv_screen_load(create_screen()); });

    check_equal_long_text();

    std::printf("%d failures\n", s_failures);
    return s_failures == 0 ? 0 : 1;
}
