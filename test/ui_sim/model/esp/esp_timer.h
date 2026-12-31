// The time stands still in the test
#pragma once

#include <cstdint>

inline int64_t esp_timer_get_time() { return 0; }
