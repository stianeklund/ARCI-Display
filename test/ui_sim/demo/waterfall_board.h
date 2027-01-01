// What the sound scope has of the board, for the video: the client's sound tap, the FFT and the PPA.
#pragma once

#include <cstdint>

#include "board_audio_format.h"

// screen gives the frame buffer as it is seen, once there is one: the copies of the sound scope go into it
void board_start(const uint16_t *(*screen)(), int width, int height);
// The audio task's part: a block of 2 ms of the radio's sound and of the microphone
void board_sound(const board_audio::Block &radio, const board_audio::Block &microphone, bool sending);
