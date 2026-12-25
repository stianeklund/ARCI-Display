// Everything runs in one task here, so there is nothing to lock
#pragma once

#include <cstdint>

inline bool g_drawing = false;  // As while a whole screen is drawn: a wait with a limit ends without the lock
inline bool lvgl_port_lock(uint32_t timeout_ms) { return !g_drawing || timeout_ms == 0; }
inline void lvgl_port_unlock() {}
