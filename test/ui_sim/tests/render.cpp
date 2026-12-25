// render <state> <out.png>   draws one state of the UI. The names are those of the reference pictures.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <span>

#include "screen.h"
#include "states.h"
#include "widgets/part.h"

// Prints the touch areas that can be reached, not those behind an open strip. In logical units
static lv_obj_tree_walk_res_t print_touch(lv_obj_t *obj, void *) {
    if (lv_obj_is_hidden(obj)) return LV_OBJ_TREE_WALK_SKIP_CHILDREN;
    lv_area_t area;
    lv_obj_get_click_area(obj, &area);
    for (const lv_obj_t *parent = lv_obj_get_parent(obj); parent != nullptr; parent = lv_obj_get_parent(parent)) {
        lv_area_t limit;
        lv_obj_get_coords(parent, &limit);
        area = {std::max(area.x1, limit.x1), std::max(area.y1, limit.y1), std::min(area.x2, limit.x2), std::min(area.y2, limit.y2)};
    }
    lv_point_t middle = {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
    if (lv_obj_is_clickable(obj) && lv_indev_search_obj(lv_obj_get_screen(obj), &middle) == obj) {
        std::printf("touch %.2f %.2f %.2f %.2f\n", area.x1 / ui::kScale, area.y1 / ui::kScale,
                    lv_area_get_width(&area) / ui::kScale, lv_area_get_height(&area) / ui::kScale);
    }
    return LV_OBJ_TREE_WALK_NEXT;
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    start_display();
    static ui::MainScreen main_screen;
    lv_obj_t *screen = nullptr;
    if (std::strncmp(argv[1], "Settings", 8) == 0) {
        screen = ui::create_screen();
        show_settings(screen, argv[1]);
    } else {
        screen = main_screen.create({});
        show_main_screen(main_screen, argv[1]);
    }
    lv_screen_load(screen);
    const double us = sim_refresh_us();
    sim_run(500);  // A strip that has just opened ignores touch
    lv_obj_tree_walk(screen, print_touch, nullptr);
    for (const sim_letter_t &letter : std::span(sim_letters, sim_letter_count)) {
        std::printf("letter %u %.2f %.2f\n", static_cast<unsigned>(letter.code),
                    static_cast<float>(letter.at.x) / ui::kScale, static_cast<float>(letter.at.y) / ui::kScale);
    }
    std::printf("%s: %u draw tasks, %.0f us on this PC\n", argv[1], sim_stats.tasks, us);
    return sim_save_png(argv[2]) ? 0 : 1;
}
