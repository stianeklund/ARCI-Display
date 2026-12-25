// render <state> <out.png>   draws one state of the UI. The names are those of the reference pictures.
#include <cstdio>
#include <cstring>

#include "sim.h"
#include "states.h"
#include "theme/screen_size.h"
#include "widgets/part.h"

// As large as on the board, so the counts are the same
static constexpr int kDrawBufferPx = ui::kScreenWidthPx > 1000 ? 720 * 50 : 800 * 20;

// Prints the part of every visible touch area that can be reached, in logical units
static lv_obj_tree_walk_res_t print_touch(lv_obj_t *obj, void *) {
    if (lv_obj_is_hidden(obj)) return LV_OBJ_TREE_WALK_SKIP_CHILDREN;
    lv_area_t area;
    lv_obj_get_click_area(obj, &area);
    if (lv_obj_is_clickable(obj)) {
        std::printf("touch %.2f %.2f %.2f %.2f\n", area.x1 / ui::kScale, area.y1 / ui::kScale,
                    lv_area_get_width(&area) / ui::kScale, lv_area_get_height(&area) / ui::kScale);
    }
    return LV_OBJ_TREE_WALK_NEXT;
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    sim_init(ui::kScreenWidthPx, ui::kScreenHeightPx, kDrawBufferPx, true);
    lv_obj_t *screen = ui::create_screen();
    lv_screen_load(screen);
    if (std::strncmp(argv[1], "Settings", 8) == 0) {
        show_settings(screen, argv[1]);
    } else {
        show_top_panel(screen, argv[1]);
        show_field(screen, argv[1]);
        show_rows(screen, argv[1]);
    }
    const double us = sim_refresh_us();
    lv_obj_tree_walk(screen, print_touch, nullptr);
    std::printf("%s: %u draw tasks, %.0f us on this PC\n", argv[1], sim_stats.tasks, us);
    return sim_save_png(argv[2]) ? 0 : 1;
}
