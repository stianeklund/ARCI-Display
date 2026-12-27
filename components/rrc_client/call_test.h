#pragma once

#include "board_audio.h"
#include "connection.h"
#include "engine.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace rrc {

// What the call test looks at
struct CallTestParts {
    Connection &connection;
    const Engine &engine;
    const board_audio::Codec &codec;
    TaskHandle_t audio;
};

// With CONFIG_RRC_CALL_TEST a low priority task makes a call, asks over CAT, logs what arrives (tag RRC_CALL), hangs
// up and calls once more. Without it this does nothing (call_test_off.cpp). Call once; the parts must live for good.
void call_test_start(const CallTestParts &parts);

}  // namespace rrc
