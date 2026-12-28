// render <state> <out.png>   draws one state of the UI. The names are those of the reference pictures.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <span>
#include <vector>

#include "screen.h"
#include "settings/keyboard_layout.h"
#include "settings/macro_keyboard.h"
#include "settings/remote_keyboard.h"
#include "states.h"
#include "widgets/part.h"

static std::vector<ui::Rect> touch_areas;  // Logical units
static const char *state_name = "";

static bool is_same(const lv_area_t &a, const lv_area_t &b) {
    return a.x1 == b.x1 && a.y1 == b.y1 && a.x2 == b.x2 && a.y2 == b.y2;
}

// The part of every visible touch area that can be reached, not those behind an open strip or page
static lv_obj_tree_walk_res_t find_touch(lv_obj_t *obj, void *main_screen) {
    using ui::kScale;
    if (lv_obj_is_hidden(obj)) return LV_OBJ_TREE_WALK_SKIP_CHILDREN;
    const auto &filter = static_cast<const ui::MainScreen *>(main_screen)->large_filter();
    if (obj == filter.obj()) {  // One object with a place for each handle
        for (const auto &zone : filter.touch()) {
            const float top = ui::main_layout::kBottomRowY + 3;
            touch_areas.push_back({zone.left, top, zone.right - zone.left, ui::kHeight - top});
        }
        return LV_OBJ_TREE_WALK_NEXT;
    }
    lv_area_t area;
    lv_obj_get_click_area(obj, &area);
    for (const lv_obj_t *parent = lv_obj_get_parent(obj); parent != nullptr; parent = lv_obj_get_parent(parent)) {
        lv_area_t limit;
        lv_obj_get_coords(parent, &limit);
        area = {std::max(area.x1, limit.x1), std::max(area.y1, limit.y1), std::min(area.x2, limit.x2), std::min(area.y2, limit.y2)};
    }
    lv_point_t middle = {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
    if (!lv_obj_is_clickable(obj) || lv_indev_search_obj(lv_obj_get_screen(obj), &middle) != obj) return LV_OBJ_TREE_WALK_NEXT;
    if (is_same(area, ui::to_px({0, 0, ui::kWidth, ui::kHeight}))) return LV_OBJ_TREE_WALK_NEXT;  // Only keeps touches away
    // A keyboard is one object with many keys
    const bool keyboard = is_same(area, ui::to_px(ui::keyboard_layout::kArea));
    if (keyboard && std::strncmp(state_name, "Settings_radio_unit", 19) == 0) {
        // The states show the layer of their last word: the signs, capital or small letters
        const ui::KeyboardLayer layer = std::strstr(state_name, "_symbols") != nullptr ? ui::KeyboardLayer::Symbols
                                        : std::strstr(state_name, "_password") != nullptr ? ui::KeyboardLayer::Upper
                                                                                         : ui::KeyboardLayer::Lower;
        for (int i = 0; i < ui::RemoteKeyboard::letter_count(layer); i++) {
            touch_areas.push_back(ui::RemoteKeyboard::letter_area(layer, i));
        }
    } else if (keyboard) {
        for (int i = 0; i < ui::MacroKeyboard::kLetterCount; i++) {
            const ui::Rect key = ui::MacroKeyboard::letter_area(i);
            const uint16_t face = sim_pixels()[ui::px(key.y + 8) * LV_HOR_RES + ui::px(key.x + 8)];
            if (face != lv_color_to_u16(ui::color::kPanel)) touch_areas.push_back(key);  // The ';' is not possible in a name
        }
    } else {
        touch_areas.push_back({area.x1 / kScale, area.y1 / kScale, lv_area_get_width(&area) / kScale,
                               lv_area_get_height(&area) / kScale});
    }
    return LV_OBJ_TREE_WALK_NEXT;
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    state_name = argv[1];
    start_display();
    static ui::MainScreen main_screen;
    lv_obj_t *screen = nullptr;
    lv_obj_t *settings = ui::create_screen();
    if (show_macros(settings, argv[1]) || show_remote(settings, argv[1])) {
        screen = settings;
    } else if (std::strncmp(argv[1], "Settings", 8) == 0) {
        screen = settings;
        show_settings(screen, argv[1]);
    } else {
        screen = main_screen.create({});
        show_main_screen(main_screen, argv[1]);
    }
    lv_screen_load(screen);
    const double us = sim_refresh_us();
    sim_run(500);  // A strip that has just opened ignores touch
    lv_obj_tree_walk(screen, find_touch, &main_screen);
    for (const ui::Rect &area : touch_areas) std::printf("touch %.2f %.2f %.2f %.2f\n", area.x, area.y, area.w, area.h);
    for (const sim_letter_t &letter : std::span(sim_letters, sim_letter_count)) {
        std::printf("letter %u %.2f %.2f\n", static_cast<unsigned>(letter.code),
                    static_cast<float>(letter.at.x) / ui::kScale, static_cast<float>(letter.at.y) / ui::kScale);
    }
    std::printf("%s: %u draw tasks, %.0f us on this PC\n", argv[1], sim_stats.tasks, us);
    return sim_save_png(argv[2]) ? 0 : 1;
}
