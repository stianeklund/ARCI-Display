#pragma once

#include <cstdint>

#include "board_audio_format.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tick_schedule.h"

namespace rrc {

// Counters and tasks of the client, for a report
struct ClientStatus {
    uint32_t dropped_ticks = 0;
    uint32_t key_events = 0;
    uint32_t speaker_underruns = 0;
    uint32_t mic_overruns = 0;
    uint32_t engine_wakes = 0;
    TaskHandle_t engine = nullptr;
    TaskHandle_t audio = nullptr;
};

// The measurements of CONFIG_RRC_KEYING_TEST. Without it every function does nothing (keying_probe_off.cpp).
// The engine and audio tasks only collect. report() writes the log.
class KeyingProbe {
public:
    // Call before the tasks run
    esp_err_t start();

    // Engine task
    void contact_closed(uint32_t edge_us);  // Time of the edge, from the pin's interrupt
    void engine_ticked(const TickSchedule::Due &due);
    void engine_rested();  // The ticks stopped
    void element_started(uint32_t tick_ms, int64_t now_us);

    // Audio task
    void speaker_block(int64_t now_us, const board_audio::Block &block);
    void mic_block(int64_t now_us, const board_audio::Block &block);

    // A low priority task, once each interval
    void report(const ClientStatus &status);

private:
    struct State;

    State *state_ = nullptr;  // Lives as long as the firmware
};

}  // namespace rrc
