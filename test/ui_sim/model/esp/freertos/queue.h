// A queue that keeps nothing: the test does not run the task behind it
#pragma once

#include "FreeRTOS.h"

struct StaticQueue_t {};
using QueueHandle_t = StaticQueue_t *;
inline QueueHandle_t xQueueCreateStatic(int, int, uint8_t *, StaticQueue_t *queue) { return queue; }
inline int xQueueReceive(QueueHandle_t, void *, TickType_t) { return 0; }
inline int xQueueOverwrite(QueueHandle_t, const void *) { return pdTRUE; }
