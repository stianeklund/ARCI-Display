// The test has no watchdog
#pragma once

inline int esp_task_wdt_reset() { return 0; }
