#include "sim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "lvgl_private.h"

sim_stats_t sim_stats;
sim_letter_t sim_letters[1024];
uint32_t sim_letter_count;
static uint16_t *s_fb;
static int s_w, s_h;
static uint32_t s_ms;
static bool s_down;
static lv_point_t s_at;
static lv_display_t *s_disp;

double sim_now_us(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER t;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1e6 / (double)f.QuadPart;
}
static uint32_t tick(void) { return s_ms; }

static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
    const int w = lv_area_get_width(a);
    const uint32_t stride = lv_draw_buf_width_to_stride(w, LV_COLOR_FORMAT_RGB565);
    for (int y = a->y1; y <= a->y2; y++, px += stride) memcpy(s_fb + y * s_w + a->x1, px, w * 2);
    sim_stats.flushes++;
    sim_stats.pixels += (uint64_t)w * lv_area_get_height(a);
    if (lv_display_flush_is_last(d)) {}
    lv_display_flush_ready(d);
}
static void on_render(lv_event_t *e) {
    lv_display_t *d = lv_event_get_target(e);
    for (uint32_t i = 0; i < d->inv_p; i++) sim_stats.areas += !d->inv_area_joined[i];
}
static void touch_read(lv_indev_t *i, lv_indev_data_t *data) {
    LV_UNUSED(i);
    data->point = s_at;
    data->state = s_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
/* A letter on the border of two strips is drawn twice */
static void note_letter(uint32_t code, int x, int y) {
    for (uint32_t i = 0; i < sim_letter_count; i++) {
        if (sim_letters[i].code == code && sim_letters[i].at.x == x && sim_letters[i].at.y == y) return;
    }
    if (sim_letter_count == sizeof sim_letters / sizeof sim_letters[0]) return;
    sim_letters[sim_letter_count].code = code;
    sim_letters[sim_letter_count].at.x = x;
    sim_letters[sim_letter_count++].at.y = y;
}
/* a draw unit that never draws and only sees each task go by */
static int32_t count_eval(lv_draw_unit_t *u, lv_draw_task_t *t) {
    LV_UNUSED(u);
    sim_stats.tasks++;
    sim_stats.by_type[t->type & 31]++;
    /* lv_draw_letter() gives the task an area that starts at the point it was called with */
    if (t->type == LV_DRAW_TASK_TYPE_LETTER) {
        note_letter(((const lv_draw_letter_dsc_t *)t->draw_dsc)->unicode, t->area.x1, t->area.y1);
    }
    return 0;
}
static int32_t count_dispatch(lv_draw_unit_t *u, lv_layer_t *l) { LV_UNUSED(u); LV_UNUSED(l); return LV_DRAW_UNIT_IDLE; }

lv_display_t *sim_init(int w, int h, uint32_t buf_px, bool count) {
    s_w = w; s_h = h;
    s_fb = calloc((size_t)w * h, 2);
    lv_init();
    lv_tick_set_cb(tick);
    if (count) {
        lv_draw_unit_t *u = lv_draw_create_unit(sizeof(lv_draw_unit_t));
        u->name = "COUNT"; u->evaluate_cb = count_eval; u->dispatch_cb = count_dispatch;
    }
    s_disp = lv_display_create(w, h);
    lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);
    void *buf = _aligned_malloc((size_t)buf_px * 2, 64);
    lv_display_set_buffers(s_disp, buf, NULL, buf_px * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_disp, flush);
    lv_display_add_event_cb(s_disp, on_render, LV_EVENT_RENDER_START, NULL);
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, touch_read);
    return s_disp;
}
void sim_reset_stats(void) {
    memset(&sim_stats, 0, sizeof sim_stats);
    sim_letter_count = 0;
}
const uint16_t *sim_pixels(void) { return s_fb; }
double sim_refresh_us(void) {
    const double t = sim_now_us();
    lv_refr_now(s_disp);
    return sim_now_us() - t;
}
void sim_run(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i++) { s_ms++; lv_timer_handler(); }
}
void sim_touch(bool down, int x, int y) { s_down = down; s_at.x = x; s_at.y = y; }

/* ---- PNG without a library: stored deflate blocks ---- */
static uint32_t crc_t[256];
static uint32_t crc(uint32_t c, const uint8_t *p, size_t n) {
    if (!crc_t[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t v = i; for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1; crc_t[i] = v; }
    while (n--) c = crc_t[(c ^ *p++) & 255] ^ (c >> 8);
    return c;
}
static void be(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void chunk(FILE *f, const char *type, const uint8_t *d, uint32_t n) {
    uint8_t h[8], c[4];
    be(h, n); memcpy(h + 4, type, 4);
    uint32_t k = crc(crc(0xFFFFFFFFu, h + 4, 4), d, n);
    be(c, k ^ 0xFFFFFFFFu);
    fwrite(h, 1, 8, f); fwrite(d, 1, n, f); fwrite(c, 1, 4, f);
}
bool sim_save_png(const char *path) {
    const size_t row = 1 + (size_t)s_w * 3, raw = row * s_h, blocks = (raw + 65534) / 65535;
    uint8_t *r = malloc(raw), *z = malloc(raw + blocks * 5 + 6), *q = z;
    for (int y = 0; y < s_h; y++) {
        uint8_t *p = r + y * row;
        *p++ = 0;
        for (int x = 0; x < s_w; x++) {
            const uint16_t v = s_fb[y * s_w + x];
            const uint8_t R = v >> 11, G = (v >> 5) & 63, B = v & 31;
            *p++ = R << 3 | R >> 2; *p++ = G << 2 | G >> 4; *p++ = B << 3 | B >> 2;
        }
    }
    *q++ = 0x78; *q++ = 1;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw; i++) { a = (a + r[i]) % 65521; b = (b + a) % 65521; }
    for (size_t i = 0; i < raw; i += 65535) {
        const uint16_t n = (uint16_t)(raw - i > 65535 ? 65535 : raw - i);
        *q++ = i + n == raw; *q++ = n & 255; *q++ = n >> 8; *q++ = ~n & 255; *q++ = (uint16_t)~n >> 8;
        memcpy(q, r + i, n); q += n;
    }
    be(q, b << 16 | a); q += 4;
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    uint8_t h[13]; be(h, s_w); be(h + 4, s_h); h[8] = 8; h[9] = 2; h[10] = h[11] = h[12] = 0;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    chunk(f, "IHDR", h, 13); chunk(f, "IDAT", z, (uint32_t)(q - z)); chunk(f, "IEND", h, 0);
    fclose(f); free(r); free(z);
    return true;
}
