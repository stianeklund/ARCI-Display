// What must not grow when something on the screen opens and closes.
#pragma once

#include <malloc.h>

#include <cstddef>

#include "lvgl.h"

inline int timer_count() {
    int count = 0;
    for (lv_timer_t *timer = lv_timer_get_next(nullptr); timer != nullptr; timer = lv_timer_get_next(timer)) count++;
    return count;
}

inline size_t heap_used() {
    size_t used = 0;
    _HEAPINFO entry = {};
    while (_heapwalk(&entry) == _HEAPOK) used += entry._useflag == _USEDENTRY ? entry._size : 0;
    return used;
}
