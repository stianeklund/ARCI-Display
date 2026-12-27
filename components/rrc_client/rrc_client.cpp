#include "rrc_client.h"

#include <cinttypes>

#include "audio_loop.h"
#include "board_audio.h"
#include "engine.h"
#include "esp_check.h"
#include "esp_log.h"
#include "key_inputs.h"
#include "keying_probe.h"
#include "keying_self_test.h"
#include "sdkconfig.h"
#include "sidetone.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_CLIENT";

#if CONFIG_RRC_PADDLE_REVERSE
constexpr bool kPaddleReverse = true;
#else
constexpr bool kPaddleReverse = false;
#endif

constexpr uint8_t kSidetoneDb = 12;  // The tone's attenuation below full scale

constexpr uint32_t kReportStackBytes = 4096;
constexpr UBaseType_t kReportPriority = 2;  // Writing the log may take long
constexpr BaseType_t kCore = 0;
constexpr TickType_t kReportTicks = pdMS_TO_TICKS(10'000);

struct Client {
    board_audio::Codec codec;
    Sidetone sidetone;
    KeyingProbe probe;
    Engine engine{sidetone, probe};
    AudioLoop audio{codec, sidetone, probe};
    StaticTask_t report_task_memory{};
    StackType_t report_stack[kReportStackBytes]{};
    bool started = false;
};

void report_task(void *context) {
    Client &client = *static_cast<Client *>(context);
    uint32_t dropped_seen = 0;
    uint32_t errors_seen = 0;
    TickType_t last_wake = xTaskGetTickCount();
    while (true) {
        vTaskDelayUntil(&last_wake, kReportTicks);
        const uint32_t dropped = client.engine.dropped_ticks();
        if (dropped != dropped_seen) {
            ESP_LOGW(TAG, "The engine stalled: %" PRIu32 " keyer ticks dropped", dropped - dropped_seen);
            dropped_seen = dropped;
        }
        const uint32_t errors = client.audio.errors();
        if (errors != errors_seen) {
            ESP_LOGW(TAG, "The codec did not take or give data %" PRIu32 " times", errors - errors_seen);
            errors_seen = errors;
        }
        client.probe.report({.dropped_ticks = dropped,
                             .key_events = client.engine.key_events(),
                             .speaker_underruns = client.codec.speaker_underruns(),
                             .mic_overruns = client.codec.mic_overruns(),
                             .engine_wakes = client.engine.wakes(),
                             .engine = client.engine.task(),
                             .audio = client.audio.task()});
    }
}

esp_err_t start(Client &client, i2c_master_bus_handle_t i2c_bus) {
    ESP_RETURN_ON_ERROR(client.codec.open(i2c_bus, CONFIG_RRC_SPEAKER_VOLUME), TAG, "Codec");
    ESP_RETURN_ON_FALSE(client.sidetone.init(), ESP_ERR_NO_MEM, TAG, "No memory for the sidetone");
    ESP_RETURN_ON_ERROR(client.probe.start(), TAG, "Keying test");

    const KeyerSettings settings = {.speed_wpm = CONFIG_RRC_KEYER_SPEED_WPM,
                                    .sidetone_hz = CONFIG_RRC_SIDETONE_HZ,
                                    .sidetone_db = kSidetoneDb,
                                    .paddle_reverse = kPaddleReverse};
    ESP_RETURN_ON_ERROR(client.engine.start(settings), TAG, "Engine");
    client.audio.start();
    xTaskCreateStaticPinnedToCore(report_task, "rrc_report", kReportStackBytes, &client, kReportPriority,
                                  client.report_stack, &client.report_task_memory, kCore);
    keying_self_test_start(client.engine);
    ESP_LOGI(TAG, "Local keying: %d wpm, %d Hz. Dot GPIO%d, dash GPIO%d, straight key GPIO%d",
             CONFIG_RRC_KEYER_SPEED_WPM, CONFIG_RRC_SIDETONE_HZ, kDotPin, kDashPin, kStraightKeyPin);
    return ESP_OK;
}

}  // namespace
}  // namespace rrc

esp_err_t rrc_client_start(i2c_master_bus_handle_t i2c_bus) {
    static rrc::Client client;  // Holds the tasks' stacks, in internal RAM
    if (client.started) {
        return ESP_ERR_INVALID_STATE;
    }
    client.started = true;  // Also after a failure: parts of it may be running
    return rrc::start(client, i2c_bus);
}
