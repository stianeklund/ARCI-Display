#pragma once

#include "client_ports.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace rrc {

// What the engine and audio tasks share. A recursive mutex: sections nest, and it has priority inheritance
class RecursiveAudioLock final : public AudioLock {
public:
    // Static memory: nothing to fail on
    RecursiveAudioLock() : mutex_(xSemaphoreCreateRecursiveMutexStatic(&memory_)) {}
    RecursiveAudioLock(const RecursiveAudioLock &) = delete;
    RecursiveAudioLock &operator=(const RecursiveAudioLock &) = delete;

    void lock() override { xSemaphoreTakeRecursive(mutex_, portMAX_DELAY); }
    void unlock() override { xSemaphoreGiveRecursive(mutex_); }

private:
    StaticSemaphore_t memory_{};
    SemaphoreHandle_t mutex_;
};

}  // namespace rrc
