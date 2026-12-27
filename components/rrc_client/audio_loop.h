#pragma once

#include <atomic>

#include "board_audio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "keying_probe.h"
#include "sidetone.h"

namespace rrc {

// The audio task: renders the sidetone into each block the speaker has room for, and takes the microphone blocks
class AudioLoop {
public:
    AudioLoop(board_audio::Codec &codec, Sidetone &sidetone, KeyingProbe &probe)
        : codec_(codec), sidetone_(sidetone), probe_(probe) {}
    AudioLoop(const AudioLoop &) = delete;
    AudioLoop &operator=(const AudioLoop &) = delete;

    // The codec must be open. The task then runs for good
    void start();

    TaskHandle_t task() const { return task_; }
    // Failed writes, and waits in which the codec moved no data
    uint32_t errors() const { return errors_.load(std::memory_order_relaxed); }

private:
    static constexpr uint32_t kStackBytes = 4096;

    static void task_entry(void *loop);
    void run();
    void fill_speaker(uint32_t blocks);

    board_audio::Codec &codec_;
    Sidetone &sidetone_;
    KeyingProbe &probe_;
    TaskHandle_t task_ = nullptr;
    std::atomic<uint32_t> errors_{0};
    uint32_t written_ = 0;
    bool amplifier_on_ = false;
    StaticTask_t task_memory_{};
    StackType_t stack_[kStackBytes]{};
};

}  // namespace rrc
