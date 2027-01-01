// Of esp-dl's header, what sound_scope.cpp uses. The transform is in waterfall_board.cpp
#pragma once

struct dl_fft_s16_t {
    int points;
};
inline void dl_fft_cfg_round(int) {}
