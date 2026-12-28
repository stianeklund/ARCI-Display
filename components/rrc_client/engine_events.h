#pragma once

#include <cstdint>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace rrc {

// What wakes the engine task, as bits of its task notification
namespace engine_event {
inline constexpr uint32_t kStart = 1u << 0;  // The pins and the connection are set up
inline constexpr uint32_t kKey = 1u << 1;    // An edge on a key line, or the 1 ms tick
inline constexpr uint32_t kWifi = 1u << 2;
inline constexpr uint32_t kRequest = 1u << 3;  // Connect or disconnect
inline constexpr uint32_t kPtt = 1u << 4;      // An edge on the PTT line, or its hold-off is over
inline constexpr uint32_t kAudio = 1u << 5;    // A frame of the microphone is ready
inline constexpr uint32_t kProtocolTimer = 1u << 6;
inline constexpr uint32_t kResolved = 1u << 7;
inline constexpr uint32_t kDatagram = 1u << 8;
inline constexpr uint32_t kCat = 1u << 9;
inline constexpr uint32_t kAsk = 1u << 10;    // The call test: ask the next CAT question
inline constexpr uint32_t kStats = 1u << 11;  // The call test wants the counters
inline constexpr uint32_t kKeyStop = 1u << 12;  // End what is being keyed
inline constexpr uint32_t kSettings = 1u << 13;  // A setting that holds at once has changed
}  // namespace engine_event

// From a task. Interrupts use xTaskNotifyFromISR themselves
inline void notify_engine(TaskHandle_t engine, uint32_t bits) {
    xTaskNotify(engine, bits, eSetBits);
}

}  // namespace rrc
