#pragma once

#include <cstdint>

#include "dl_fft_base.h"
#include "esp_err.h"

dl_fft_s16_t *dl_rfft_s16_init(int points, uint32_t caps);
esp_err_t dl_rfft_s16_hp_run(dl_fft_s16_t *fft, int16_t *data, int in_exponent, int *out_exponent);
