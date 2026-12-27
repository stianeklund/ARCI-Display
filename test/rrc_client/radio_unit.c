/* The board of the radio unit, after the fake platform of OpenRRC's test/test_app_main.c */
#include "radio_unit.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/app_main.h"

enum { CAT_LOG_MAX = 4096, FIFO_MAX = 4096, COMMAND_MAX = 64, BYTES_PER_MS = 11 /* 115200 baud */, IIR_THRE = 2, IIR_RDA = 4 };

struct radio_unit {
    bool keyer_ptt;
    struct app app;
    struct platform_hal hal;
    struct radio_unit_io io;
    char password[16];
    int audio_quality; /* -1: the default of the program */
    bool verbose;
    bool receiving; /* Inside app_udp_rx */

    bool pin_level[RC_PIN_COUNT];

    /* TS-480 on COM0 */
    bool powered;
    uint8_t ier;
    char command[COMMAND_MAX];
    size_t command_len;
    uint8_t fifo[FIFO_MAX];
    size_t fifo_first, fifo_count;
    size_t arrived; /* Of those in the FIFO, the ones that are through the serial line */
    unsigned tx_commands;
    char cat_log[CAT_LOG_MAX];
    char cat_taken[CAT_LOG_MAX];

    unsigned tone_hz;
    int tone_amplitude;
    double tone_phase;
    int16_t heard[RADIO_UNIT_HEARD_MAX];
    size_t heard_next;
};

/* ---- TS-480 ---- */

static void radio_says(struct radio_unit *u, const char *text)
{
    for (; *text != '\0' && u->fifo_count < FIFO_MAX; ++text)
        u->fifo[(u->fifo_first + u->fifo_count++) % FIFO_MAX] = (uint8_t)*text;
}

static void radio_command(struct radio_unit *u)
{
    const char *c = u->command;

    (void)strncat(u->cat_log, c, CAT_LOG_MAX - strlen(u->cat_log) - 1);
    if ((c[0] == 'T' || c[0] == 't') && (c[1] == 'X' || c[1] == 'x'))
        ++u->tx_commands;
    if (strcmp(c, "PS1;") == 0)
        u->powered = true;
    else if (strcmp(c, "PS0;") == 0)
        u->powered = false;
    else if (strcmp(c, "PS;") == 0)
        radio_says(u, u->powered ? "PS1;" : "PS0;");
    else if (!u->powered)
        return;
    else if (strcmp(c, "ID;") == 0)
        radio_says(u, "ID020;");
    else if (strcmp(c, "FA;") == 0)
        radio_says(u, "FA00014074000;");
    else if (strcmp(c, "IF;") == 0)
        radio_says(u, "IF00014074000     +00000000002000000 ;");
}

static uint8_t u2_lsr(void *c)
{
    const struct radio_unit *u = c;

    return (uint8_t)(0x20u | (u->arrived != 0 ? 0x01u : 0u));
}
static uint8_t u2_rbr(void *c)
{
    struct radio_unit *u = c;
    uint8_t b = 0;

    if (u->arrived != 0) {
        --u->arrived;
        b = u->fifo[u->fifo_first];
        u->fifo_first = (u->fifo_first + 1) % FIFO_MAX;
        --u->fifo_count;
    }
    return b;
}
static void u2_thr(void *c, uint8_t b)
{
    struct radio_unit *u = c;

    if (u->command_len + 1 < COMMAND_MAX)
        u->command[u->command_len++] = (char)b;
    if (b == ';') {
        u->command[u->command_len] = '\0';
        u->command_len = 0;
        radio_command(u);
    }
}
static void u2_ier_clear(void *c, uint8_t bits) { ((struct radio_unit *)c)->ier &= (uint8_t)~bits; }
static void u2_ier_set(void *c, uint8_t bits) { ((struct radio_unit *)c)->ier |= bits; }

/* The other UARTs have nothing connected */
static uint8_t u_lsr(void *c) { (void)c; return 0x20; }
static uint8_t u_rbr(void *c) { (void)c; return 0; }
static void u_thr(void *c, uint8_t b) { (void)c; (void)b; }
static void u_ier(void *c, uint8_t b) { (void)c; (void)b; }

/* ---- system ---- */
static void s_wdt(void *c, uint32_t ms) { (void)c; (void)ms; }
static void s_feed(void *c) { (void)c; }
static void s_reset(void *c, uint32_t d, uint8_t r)
{
    (void)c;
    fprintf(stderr, "radio unit asked for a reset after %u ms, reason %u\n", (unsigned)d, (unsigned)r);
    abort();
}
static void s_nop(void *c) { (void)c; }
static void s_pins(void *c, enum platform_pin_stage st, uint8_t rev) { (void)c; (void)st; (void)rev; }
static bool s_false(void *c) { (void)c; return false; }
static bool s_true(void *c) { (void)c; return true; }
static uint32_t s_rsid(void *c) { (void)c; return 0xf; }
static void s_rev(void *c, uint8_t rev) { (void)c; (void)rev; }
static void s_idle(void *c) { app_tick_1ms(&((struct radio_unit *)c)->app); }
static void s_log(void *c, const char *line)
{
    if (((const struct radio_unit *)c)->verbose)
        printf("    radio unit: %s\n", line);
}
static void s_sysinfo(void *c, struct system_info_data *out)
{
    (void)c;
    memset(out, 0, sizeof *out);
    out->hw_revision = 8;
    out->compiler = "host";
    out->build_stamp = "host";
}

/* ---- store ---- */
static bool st_load(void *c, struct settings *out)
{
    const struct radio_unit *u = c;
    struct settings_default_params p = {SETTINGS_UNIT_RADIO, 4, 4, false};

    memset(out, 0, sizeof *out);
    settings_set_defaults(out, &p);
    out->raw[0x142] = 20;    /* program mode */
    out->raw[0x246] = 1;     /* keyer on */
    out->raw[0x247] = 25;    /* wpm */
    out->raw[0x287] = 1;     /* OUT0 mode: keyer */
    out->raw[0x2a4] = u->keyer_ptt ? 1 : 0; /* Keyer operates PTT */
    (void)settings_set_string(out, SETTING_SIP_PASSWORD, u->password);
    if (u->audio_quality >= 0)
        settings_set_number(out, SETTING_AUDIO_Q, (uint32_t)u->audio_quality);
    settings_seal(out, true);
    return true;
}
static bool st_save(void *c, const struct settings *s) { (void)c; (void)s; return true; }
static void st_factory(void *c, uint8_t dev, uint8_t mode) { (void)c; (void)dev; (void)mode; }

/* ---- serial ---- */
static void se_program(void *c, enum uart_id id, const struct uart_open_plan *p) { (void)c; (void)id; (void)p; }
static void se_txd(void *c, bool on) { (void)c; (void)on; }

/* ---- flash, adc ---- */
static bool fl_bus(void *c) { (void)c; return true; }
static void fl_sel(void *c, bool a) { (void)c; (void)a; }
static void fl_xchg(void *c, uint8_t *b, size_t n) { (void)c; memset(b, 0, n); }
static void ad_or(void *c, uint32_t b) { (void)c; (void)b; }
static uint32_t ad_dr(void *c, unsigned ch)
{
    (void)c;
    const uint32_t raw = ch == ADC_CHANNEL_HW_REV ? 0x100u : ch == ADC_CHANNEL_SUPPLY ? 100u : 0u;

    return raw << ADC_DR_RESULT_SHIFT;   /* USB power: the Ethernet start is skipped */
}
static uint32_t ad_stat(void *c) { (void)c; return ADC_STAT_DONE5; }

/* ---- ext io, led, eth ---- */
static uint8_t x_p2(void *c) { (void)c; return 0xff; }   /* the contacts are open */
static void x_setpol(void *c, unsigned n, bool r) { (void)c; (void)n; (void)r; }
static void x_clear(void *c, unsigned n) { (void)c; (void)n; }
static bool x_install(void *c, unsigned n) { (void)c; (void)n; return true; }
static void x_irq(void *c, unsigned n, bool e) { (void)c; (void)n; (void)e; }
static void led_drive(void *c, enum status_led_channel ch, bool on) { (void)c; (void)ch; (void)on; }
static uint32_t e_rd(void *c, enum eth_reg r) { (void)c; (void)r; return 0; }
static void e_wr(void *c, enum eth_reg r, uint32_t v) { (void)c; (void)r; (void)v; }
static uint32_t e_m32(void *c, uint32_t a) { (void)c; (void)a; return 0; }
static void e_w32(void *c, uint32_t a, uint32_t v) { (void)c; (void)a; (void)v; }
static void e_mr(void *c, uint32_t a, uint8_t *d, size_t n) { (void)c; (void)a; memset(d, 0, n); }
static void e_mw(void *c, uint32_t a, const uint8_t *d, size_t n) { (void)c; (void)a; (void)d; (void)n; }
static void e_rst_led(void *c, bool on) { (void)c; (void)on; }
static void e_loops(void *c, uint32_t n) { (void)c; (void)n; }

/* ---- net ---- */
static void n_stack(void *c, const struct platform_net_params *p) { (void)c; (void)p; }
static bool n_addr(void *c, uint8_t ip[4]) { (void)c; ip[0] = 10; ip[1] = 0; ip[2] = 0; ip[3] = 2; return true; }
static bool n_open(void *c, enum platform_socket s, uint16_t port, uint8_t tos)
{
    (void)c; (void)s; (void)port; (void)tos;
    return true;
}
static void n_close(void *c, enum platform_socket s) { (void)c; (void)s; }
static bool n_send(void *c, enum platform_socket s, const uint8_t ip[4], uint16_t port, const uint8_t *d, size_t n)
{
    const struct radio_unit *u = c;

    if (s == PLATFORM_SOCKET_SIP)
        u->io.send(u->io.ctx, RADIO_UNIT_SIP, ip, port, d, n);
    else if (s == PLATFORM_SOCKET_RTP)
        u->io.send(u->io.ctx, RADIO_UNIT_RTP, ip, port, d, n);
    else if (s == PLATFORM_SOCKET_RADIO)
        u->io.send(u->io.ctx, RADIO_UNIT_RADIO, ip, port, d, n);
    return true;
}
static bool n_bcast(void *c, enum platform_socket s, const uint8_t *d, size_t n, uint16_t p)
{
    (void)c; (void)s; (void)d; (void)n; (void)p;
    return true;
}
static void n_dnsreq(void *c, const char *h) { (void)c; (void)h; }
static bool n_dnsres(void *c, uint8_t ip[4]) { (void)c; (void)ip; return false; }
static bool n_wifi(void *c) { (void)c; return false; }

/* The main loop of the program calls this each pass. A call that restarts a call of the same caller waits for the radio
 * inside app_udp_rx, in a loop of its own, until the 10 ms tick has counted: the timer interrupt goes on meanwhile. */
static void n_poll(void *c)
{
    struct radio_unit *u = c;

    if (u->receiving && !radioctrl_settle_done(&u->app.radio.rc))
        app_tick_1ms(&u->app);
}

/* ---- gpio, audio, services, radio ---- */
static void g_write(void *c, enum radioctrl_pin p, bool v)
{
    if ((unsigned)p < RC_PIN_COUNT)
        ((struct radio_unit *)c)->pin_level[p] = v;
}
static bool g_read(void *c, enum radioctrl_pin p) { (void)c; (void)p; return false; }
static bool g_rdx(void *c, enum radio_modes_pin p) { (void)c; (void)p; return false; }
static void g_wrx(void *c, enum radio_modes_pin p, bool v) { (void)c; (void)p; (void)v; }

static void a_log(void *c, uint8_t tag, const char *t) { (void)c; (void)tag; (void)t; }
static void a_codec(void *c, enum audio_codec_type t) { (void)c; (void)t; }
static void a_rate(void *c, enum audio_codec_type t, uint16_t hz) { (void)c; (void)t; (void)hz; }
static void a_hp(void *c, enum audio_codec_type t, uint8_t v) { (void)c; (void)t; (void)v; }
static void a_bypass(void *c, enum audio_codec_type t, bool on) { (void)c; (void)t; (void)on; }
static void a_tone(void *c, unsigned v, const struct audio_tone_note *n, unsigned k) { (void)c; (void)v; (void)n; (void)k; }
static void a_tone_release(void *c, unsigned v, uint16_t ms) { (void)c; (void)v; (void)ms; }
static void a_tone_stop(void *c, unsigned v) { (void)c; (void)v; }
static bool a_tone_playing(void *c, unsigned v) { (void)c; (void)v; return false; }
static int32_t m_play(void *c) { (void)c; return 0; }
static void m_rec(void *c, int32_t s) { (void)c; (void)s; }
static void m_tones(void *c, struct audio_tone_mix *o) { (void)c; memset(o, 0, sizeof *o); }
static bool i_pending(void *c) { (void)c; return false; }
static uint32_t i_read(void *c) { (void)c; return 0; }
static void i_write(void *c, uint32_t w) { (void)c; (void)w; }
static void i_end(void *c) { (void)c; }
static bool i_step(void *c, enum i2s_hw_step s) { (void)c; (void)s; return true; }
static void sp_mute(void *c, bool m) { (void)c; (void)m; }

/* The service of the SIP notices. The port plays tones for them (console_actions_sip_audio_notice) and leaves the audio
 * path alone; the tone generator of this board is silent */
static void sv_run(void *c, enum app_service s)
{
    struct radio_unit *u = c;

    if (s == APP_SERVICE_SIP_AUDIO_NOTICE)
        (void)sip_session_take_notice(&u->app.sip);
}
static void sv_cdc(void *c) { (void)c; }
static uint8_t sv_stored(void *c, bool *valid) { (void)c; *valid = true; return 0; }
static void sv_store(void *c, uint8_t p) { (void)c; (void)p; }
static void sv_leds(void *c, uint8_t p) { (void)c; (void)p; }
static bool r_false(void *c) { (void)c; return false; }
static void r_pulse(void *c, const uint8_t *s, size_t n, uint8_t e) { (void)c; (void)s; (void)n; (void)e; }
static void r_pulse_ptt(void *c, bool on) { (void)c; (void)on; }
static void r_pulse_trace(void *c, bool on, void (*print)(void *, const char *), void *pc)
{
    (void)c; (void)on; (void)print; (void)pc;
}
static bool r_take(void *c, const uint8_t **d, size_t *n) { (void)c; (void)d; (void)n; return false; }

static void build_hal(struct platform_hal *h, struct radio_unit *u)
{
    memset(h, 0, sizeof *h);
    h->system = (struct platform_system_hal){u, s_wdt, s_feed, s_reset, s_nop, s_pins, s_false, s_false, s_false,
                                             s_nop, s_true, s_rsid, s_rev, s_nop, s_idle, s_nop, s_log, NULL, NULL,
                                             NULL, s_sysinfo, NULL, NULL, NULL};
    h->store = (struct platform_store_hal){u, st_load, st_save, NULL, st_factory, NULL, NULL};
    h->serial = (struct platform_serial_hal){u, se_program, se_txd, s_nop, s_nop, s_nop};
    for (unsigned i = 0; i < UART_ID_COUNT; ++i)
        h->uart[i] = (struct uart_hal){u, u_lsr, u_rbr, u_thr, u_ier, u_ier, NULL, NULL, NULL, NULL, NULL};
    h->uart[UART_ID_2] = (struct uart_hal){u, u2_lsr, u2_rbr, u2_thr, u2_ier_clear, u2_ier_set,
                                           NULL, NULL, NULL, NULL, NULL};
    h->flash = (struct spi_flash_hal){u, fl_bus, fl_sel, fl_xchg, NULL, NULL};
    h->adc = (struct adc_hal){u, ad_or, ad_or, ad_or, ad_or, ad_dr, ad_stat};
    h->ext_io = (struct ext_io_hal){u, x_p2, x_p2, x_setpol, x_clear, x_setpol, x_install, x_irq, NULL, NULL};
    h->ext_io.configure_edge = (void (*)(void *, unsigned, bool))x_setpol;
    h->led = (struct status_led_hal){u, led_drive};
    h->eth = (struct eth_hal){u, e_rd, e_wr, e_m32, e_w32, e_mr, e_mw, s_true, e_rst_led, e_loops};
    h->net = (struct platform_net_hal){u, n_stack, s_true, n_stack, s_true, n_addr, n_poll, n_open, n_close, n_send,
                                       n_bcast, n_dnsreq, n_dnsres, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
                                       NULL, NULL, NULL, NULL, n_wifi};
    h->gpio = (struct platform_gpio_hal){u, g_write, g_read, g_rdx, g_wrx, s_nop, NULL};
    h->audio.ctx = u;
    h->audio.control = (struct audio_control_hal){u, a_log, a_codec, a_codec, a_rate, a_hp, a_bypass, a_tone,
                                                  a_tone_stop, a_tone_playing, a_tone_release};
    h->audio.mixer = (struct audio_mixer_hal){u, m_play, m_rec, m_tones, a_log};
    h->audio.i2s = (struct i2s_audio_hal){u, i_pending, i_read, i_write, i_end, i_step};
    h->audio.speaker_mute = sp_mute;
    h->services = (struct platform_services_hal){u, sv_run, sv_cdc, sv_stored, sv_store, sv_leds};
    h->radio = (struct platform_radio_hal){u, r_false, r_false, r_false, r_pulse, r_pulse_ptt, s_nop, r_pulse_trace,
                                           r_take, s_nop};
}

static void boot(struct radio_unit *u)
{
    memset(&u->app, 0, sizeof u->app);
    memset(u->pin_level, 0, sizeof u->pin_level);
    u->ier = 0;
    u->command_len = 0;
    u->fifo_count = 0;
    u->arrived = 0;
    build_hal(&u->hal, u);
    app_init(&u->app, &u->hal);
    if (app_boot(&u->app) != APP_BOOT_OK) {
        fprintf(stderr, "radio unit does not boot\n");
        abort();
    }
}

struct radio_unit *radio_unit_create(const char *password, const struct radio_unit_io *io)
{
    struct radio_unit *u = calloc(1, sizeof *u);

    if (u == NULL)
        abort();
    u->io = *io;
    u->audio_quality = -1;
    (void)snprintf(u->password, sizeof u->password, "%s", password);
    boot(u);
    return u;
}

void radio_unit_destroy(struct radio_unit *u) { free(u); }

void radio_unit_restart(struct radio_unit *u) { boot(u); }

static void run_uart(struct radio_unit *u)
{
    u->arrived += BYTES_PER_MS;
    if (u->arrived > u->fifo_count)
        u->arrived = u->fifo_count;
    while (u->arrived != 0)
        app_uart_isr(&u->app, UART_ID_2, IIR_RDA);
    if ((u->ier & UART_IER_THRE) != 0)
        app_uart_isr(&u->app, UART_ID_2, IIR_THRE);
}

static void run_audio(struct radio_unit *u)
{
    const unsigned samples_per_ms = u->app.coding.rate_khz;

    for (unsigned i = 0; i < samples_per_ms; ++i) {
        int32_t in = 0;

        if (u->tone_hz != 0) {
            u->tone_phase += 2.0 * 3.14159265358979323846 * u->tone_hz / (samples_per_ms * 1000.0);
            in = (int32_t)(sin(u->tone_phase) * u->tone_amplitude) * 65536;
        }
        audio_mixer_tick(&u->app.mixer, in, in);
        u->heard[u->heard_next] = (int16_t)(u->app.mixer.out_l >> 16);
        u->heard_next = (u->heard_next + 1) % RADIO_UNIT_HEARD_MAX;
    }
}

void radio_unit_tick_ms(struct radio_unit *u)
{
    app_tick_1ms(&u->app);
    app_poll(&u->app);
    run_uart(u);
    app_poll(&u->app);
    run_audio(u);
}

void radio_unit_receive(struct radio_unit *u, enum radio_unit_socket socket, const uint8_t ip[4], uint16_t port,
                        const uint8_t *data, size_t len)
{
    static const enum platform_socket sockets[] = {PLATFORM_SOCKET_SIP, PLATFORM_SOCKET_RTP, PLATFORM_SOCKET_RADIO};

    u->receiving = true;
    app_udp_rx(&u->app, sockets[socket], ip, port, data, len);
    app_poll(&u->app);
    u->receiving = false;
}

void radio_unit_set_audio_quality(struct radio_unit *u, unsigned quality)
{
    u->audio_quality = (int)quality;
    settings_set_number(&u->app.settings, SETTING_AUDIO_Q, quality);
    u->app.audio_quality = (uint8_t)quality;
    (void)audio_coding_select(&u->app.coding, (int)quality);
}

unsigned radio_unit_rate_hz(const struct radio_unit *u) { return u->app.coding.sample_rate_hz; }

void radio_unit_set_tone(struct radio_unit *u, unsigned hz, int amplitude)
{
    u->tone_hz = hz;
    u->tone_amplitude = amplitude;
}

void radio_unit_heard(const struct radio_unit *u, int16_t *out, size_t count)
{
    size_t at = (u->heard_next + RADIO_UNIT_HEARD_MAX - count) % RADIO_UNIT_HEARD_MAX;

    for (size_t i = 0; i < count; ++i, at = (at + 1) % RADIO_UNIT_HEARD_MAX)
        out[i] = u->heard[at];
}

void radio_unit_set_continuous_audio(struct radio_unit *u, bool on)
{
    const enum rtp_tx_mode mode = on ? RTP_TX_CONTINUOUS : RTP_TX_NORMAL;

    settings_set_number(&u->app.settings, SETTING_RTP_TX_MODE, (uint32_t)mode);
    u->app.rtp_env.tx_mode = mode;
}

unsigned radio_unit_tx_commands(const struct radio_unit *u) { return u->tx_commands; }

bool radio_unit_ptt(const struct radio_unit *u) { return u->pin_level[RC_PIN_RADIO_PTT]; }
void radio_unit_set_keyer_ptt(struct radio_unit *u, bool on)
{
    u->keyer_ptt = on;
    radio_unit_restart(u);
}

bool radio_unit_key(const struct radio_unit *u) { return u->pin_level[RC_PIN_OUT0]; }
int radio_unit_call_state(const struct radio_unit *u) { return (int)u->app.sip.state; }
void radio_unit_hang_up(struct radio_unit *u) { sip_session_command(&u->app.sip, SIP_CMD_HANGUP, NULL); }
bool radio_unit_radio_powered(const struct radio_unit *u) { return u->powered; }
void radio_unit_set_audio_off(struct radio_unit *u, bool off) { app_audio_off_set(&u->app, off); }

const char *radio_unit_take_cat(struct radio_unit *u)
{
    memcpy(u->cat_taken, u->cat_log, sizeof u->cat_taken);
    u->cat_log[0] = '\0';
    return u->cat_taken;
}

void radio_unit_cat_from_radio(struct radio_unit *u, const char *text) { radio_says(u, text); }

void radio_unit_verbose(struct radio_unit *u, bool on) { u->verbose = on; }
