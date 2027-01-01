// Of the client, what sound_scope.cpp uses: the sound on its way past. waterfall_board.cpp has it on the real tap
#pragma once

#include <cstddef>

#include "esp_err.h"
#include "rrc_client_sound.h"

esp_err_t rrc_client_sound_open(rrc::SoundSource source);
void rrc_client_sound_close();
void rrc_client_sound_rest();
size_t rrc_client_sound_read(int16_t *samples, size_t max);
