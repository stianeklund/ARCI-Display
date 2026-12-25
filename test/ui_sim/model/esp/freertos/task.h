// A task that never runs
#pragma once

#include "FreeRTOS.h"

struct StaticTask_t {};
using TaskHandle_t = StaticTask_t *;
inline TaskHandle_t xTaskCreateStaticPinnedToCore(void (*)(void *), const char *, uint32_t, void *, int, StackType_t *,
                                                  StaticTask_t *task, int) {
    return task;
}
