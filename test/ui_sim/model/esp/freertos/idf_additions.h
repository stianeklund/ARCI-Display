// A task with its stack in the external memory. The test that needs one has its own
#pragma once

#include "task.h"

using BaseType_t = int;
using UBaseType_t = unsigned;
#define pdPASS 1

BaseType_t xTaskCreatePinnedToCoreWithCaps(void (*function)(void *), const char *name, uint32_t stack, void *argument,
                                           UBaseType_t priority, TaskHandle_t *task, BaseType_t core, uint32_t caps);
uint32_t ulTaskNotifyTake(int clear, TickType_t wait);
void xTaskNotifyGive(TaskHandle_t task);
TickType_t xTaskGetTickCount();
