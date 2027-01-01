// Of the PPA driver, what sound_scope.cpp uses. waterfall_board.cpp copies at once and calls back before it returns
#pragma once

#include <cstddef>
#include <cstdint>

#include "esp_err.h"

typedef struct ppa_client_t *ppa_client_handle_t;
struct ppa_event_data_t {};

// ARGB8888: two pixels of the screen, one above the other, copied as one
typedef enum { PPA_SRM_COLOR_MODE_ARGB8888, PPA_SRM_COLOR_MODE_RGB565 } ppa_srm_color_mode_t;
enum { PPA_OPERATION_SRM = 1, PPA_SRM_ROTATION_ANGLE_270 = 270, PPA_TRANS_MODE_NON_BLOCKING = 1 };

struct ppa_client_config_t {
    int oper_type;
    uint32_t max_pending_trans_num;
};
struct ppa_event_callbacks_t {
    bool (*on_trans_done)(ppa_client_handle_t, ppa_event_data_t *, void *);
};
struct ppa_srm_oper_config_t {
    struct {
        const void *buffer;
        uint32_t pic_w, pic_h, block_w, block_h, block_offset_x, block_offset_y;
        ppa_srm_color_mode_t srm_cm;
    } in;
    struct {
        void *buffer;
        uint32_t buffer_size, pic_w, pic_h, block_offset_x, block_offset_y;
        ppa_srm_color_mode_t srm_cm;
    } out;
    int rotation_angle;
    float scale_x, scale_y;
    int mode;
    void *user_data;
};

esp_err_t ppa_register_client(const ppa_client_config_t *config, ppa_client_handle_t *client);
esp_err_t ppa_client_register_event_callbacks(ppa_client_handle_t client, const ppa_event_callbacks_t *callbacks);
esp_err_t ppa_do_scale_rotate_mirror(ppa_client_handle_t client, const ppa_srm_oper_config_t *config);
