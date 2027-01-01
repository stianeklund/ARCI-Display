// What stands in for the board around components/sound_scope/sound_scope.cpp, which is built here unchanged. The tap is
// the client's own (rrc::SoundTap). The FFT is the one of the tests on the PC, not esp-dl's. The PPA turns each block by
// 270 degrees into a portrait frame buffer; here the block goes unturned into the picture as it is seen.
#include "waterfall_board.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>

#include "dl_rfft.h"
#include "driver/ppa.h"
#include "esp_lcd_mipi_dsi.h"
#include "pc_fft.h"
#include "rrc_client.h"
#include "sound_scope.h"
#include "sound_tap.h"

namespace {

const uint16_t *(*s_frame)() = nullptr;
uint16_t *s_screen = nullptr;
int s_width = 0, s_height = 0;
rrc::SoundTap s_tap;
std::array<int16_t, rrc::SoundTap::kSamples> s_ring{};
ppa_event_callbacks_t s_callbacks{};

}  // namespace

void board_start(const uint16_t *(*screen)(), int width, int height) {
    s_frame = screen;
    s_width = width;
    s_height = height;
    s_tap.set_storage(s_ring.data());
    static int s_panel;
    sound_scope::start(reinterpret_cast<esp_lcd_panel_handle_t>(&s_panel));  // Only passed on
}

void board_sound(const board_audio::Block &radio, const board_audio::Block &microphone, bool sending) {
    s_tap.write(radio, microphone, sending);
}

esp_err_t rrc_client_sound_open(rrc::SoundSource source) {
    s_tap.open(source);
    return ESP_OK;
}
void rrc_client_sound_close() { s_tap.close(); }
void rrc_client_sound_rest() { s_tap.rest(); }
size_t rrc_client_sound_read(int16_t *samples, size_t max) { return s_tap.read(samples, max); }

dl_fft_s16_t *dl_rfft_s16_init(int points, uint32_t) { return new dl_fft_s16_t{points}; }
esp_err_t dl_rfft_s16_hp_run(dl_fft_s16_t *fft, int16_t *data, int in_exponent, int *out_exponent) {
    *out_exponent = transform(nullptr, data, static_cast<size_t>(fft->points), in_exponent);
    return ESP_OK;
}

esp_err_t esp_lcd_dpi_panel_get_frame_buffer(esp_lcd_panel_handle_t, uint32_t, void **buffer) {
    s_screen = const_cast<uint16_t *>(s_frame());
    *buffer = s_screen;
    return s_screen != nullptr ? ESP_OK : ESP_FAIL;
}

esp_err_t ppa_register_client(const ppa_client_config_t *, ppa_client_handle_t *client) {
    static int s_client;
    *client = reinterpret_cast<ppa_client_handle_t>(&s_client);
    return ESP_OK;
}
esp_err_t ppa_client_register_event_callbacks(ppa_client_handle_t, const ppa_event_callbacks_t *callbacks) {
    s_callbacks = *callbacks;
    return ESP_OK;
}

// With ARGB8888 a pixel of the copy is two of the screen, the upper one in its upper half, and the panel's rows are
// halved with it
esp_err_t ppa_do_scale_rotate_mirror(ppa_client_handle_t client, const ppa_srm_oper_config_t *config) {
    const auto &in = config->in;
    const int rows = in.srm_cm == PPA_SRM_COLOR_MODE_ARGB8888 ? 2 : 1;  // Of the screen in a row of the copy
    const int left = static_cast<int>(config->out.block_offset_y);
    const int top = static_cast<int>(config->out.pic_w - config->out.block_offset_x - in.block_h) * rows;
    const int width = static_cast<int>(in.block_w), height = static_cast<int>(in.block_h) * rows;
    if (config->rotation_angle != PPA_SRM_ROTATION_ANGLE_270 || left < 0 || top < 0 || left + width > s_width ||
        top + height > s_height) {
        std::fprintf(stderr, "FAILED: a copy that does not fit the screen\n");
        std::exit(1);
    }
    for (uint32_t y = 0; y < in.block_h; ++y) {
        const size_t from = size_t{in.pic_w} * (in.block_offset_y + y) + in.block_offset_x;
        uint16_t *to = s_screen + size_t(s_width) * (top + static_cast<int>(y) * rows) + left;
        if (rows == 1) {
            std::copy_n(static_cast<const uint16_t *>(in.buffer) + from, width, to);
            continue;
        }
        const auto *pairs = static_cast<const uint32_t *>(in.buffer) + from;
        for (int x = 0; x < width; ++x) {
            to[x] = static_cast<uint16_t>(pairs[x] >> 16);
            to[x + s_width] = static_cast<uint16_t>(pairs[x]);
        }
    }
    ppa_event_data_t event;
    s_callbacks.on_trans_done(client, &event, config->user_data);
    return ESP_OK;
}
