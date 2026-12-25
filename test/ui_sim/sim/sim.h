/* Host display for LVGL: RGB565, partial rendering into a small buffer, copied to a framebuffer in memory.
   No window and no SDL. Time and touch are under control of the test, so every run gives the same picture. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    uint32_t flushes;      /* strips sent to the panel */
    uint64_t pixels;       /* pixels drawn and sent */
    uint32_t areas;        /* dirty areas after joining */
    uint32_t tasks;        /* draw tasks created, only with count = true */
    uint32_t by_type[32];
} sim_stats_t;
extern sim_stats_t sim_stats;
/* buf_px: the size of the draw buffer of the board: 800*20 (Sunton), 720*50 (P4) */
lv_display_t *sim_init(int w, int h, uint32_t buf_px, bool count);
/* Characters drawn since the last reset, one entry for each place on the screen */
typedef struct {
    uint32_t code;
    lv_point_t at;         /* its middle, on the line the letters stand on */
} sim_letter_t;
extern sim_letter_t sim_letters[1024];
extern uint32_t sim_letter_count;
void sim_reset_stats(void);
double sim_refresh_us(void);                 /* draw what is dirty now, returns the time */
void sim_run(uint32_t ms);                   /* let LVGL timers and touch run for ms of simulated time */
void sim_touch(bool down, int x, int y);     /* where the finger is from now on, in pixels */
bool sim_save_png(const char *path);
const uint16_t *sim_pixels(void);            /* what the screen shows, row by row */
double sim_now_us(void);
#ifdef __cplusplus
}
#endif
