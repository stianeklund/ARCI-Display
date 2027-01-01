// The stand-in of the tests, and the one call more that sound_scope.cpp makes
#pragma once

#include "../../../model/esp/freertos/task.h"

inline void vTaskDelay(TickType_t) {}
