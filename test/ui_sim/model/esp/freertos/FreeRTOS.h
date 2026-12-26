// What the tested code uses of the FreeRTOS header
#pragma once

#include <cstdint>

using TickType_t = uint32_t;
using StackType_t = uint8_t;
#define pdMS_TO_TICKS(ms) (ms)
#define pdTICKS_TO_MS(ticks) (ticks)
#define portMAX_DELAY UINT32_MAX
#define pdTRUE 1
