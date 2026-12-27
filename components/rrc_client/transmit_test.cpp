#include <cinttypes>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "transmit_test.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_TX";

constexpr uint32_t kSeconds = CONFIG_RRC_TRANSMIT_TEST_MINUTES * 60;
constexpr TickType_t kLineTicks = pdMS_TO_TICKS(1000);
constexpr TickType_t kHangUpTicks = pdMS_TO_TICKS(5000);
constexpr TickType_t kSnapshotTicks = pdMS_TO_TICKS(500);

constexpr uint32_t kStackBytes = 4096;
constexpr UBaseType_t kPriority = 2;
constexpr BaseType_t kCore = 0;

class TransmitTest {
public:
    explicit TransmitTest(const TransmitTestParts &parts) : parts_(parts) {}

    void run() {
        ESP_LOGI(TAG, "transmit test: %d minutes. Only the PTT contact on GPIO%d keys, for %d s at most",
                 CONFIG_RRC_TRANSMIT_TEST_MINUTES, CONFIG_RRC_PTT_PIN, CONFIG_RRC_TX_LIMIT_S);
        if (!parts_.connection.request(Connection::Request::kConnect)) {
            ESP_LOGE(TAG, "the connect request was not taken");
        }
        TickType_t wake = xTaskGetTickCount();
        for (uint32_t second = 0; second < kSeconds; ++second) {
            vTaskDelayUntil(&wake, kLineTicks);
            log_line();
        }
        if (!parts_.connection.request(Connection::Request::kDisconnect)) {
            ESP_LOGE(TAG, "the disconnect request was not taken");
        }
        vTaskDelay(kHangUpTicks);
        log_line();
        ESP_LOGI(TAG, "transmit test done: hung up, no more calls");
    }

private:
    void log_line() {
        Connection::Snapshot snapshot;
        if (!parts_.connection.snapshot(snapshot, kSnapshotTicks)) {
            ESP_LOGE(TAG, "the engine does not answer");
            return;
        }
        const ConnectionStatus status = parts_.connection.status();
        const LevelMeter::Level microphone = parts_.microphone.read();
        const uint32_t heard = snapshot.received.frames;
        ESP_LOGI(TAG,
                 "state %s, reason %s, PTT %s for %" PRIu32 " s, microphone peak %.1f rms %.1f dBFS, frames sent %" PRIu32
                 " (+%" PRIu32 ") heard %" PRIu32 " (+%" PRIu32 ")",
                 to_text(status.state), to_text(status.reason), to_text(snapshot.ptt), snapshot.ptt_on_ms / 1000,
                 static_cast<double>(microphone.peak_dbfs), static_cast<double>(microphone.rms_dbfs),
                 snapshot.frames_sent, snapshot.frames_sent - sent_, heard, heard - heard_);
        sent_ = snapshot.frames_sent;
        heard_ = heard;
    }

    TransmitTestParts parts_;
    uint32_t sent_ = 0;
    uint32_t heard_ = 0;
};

void transmit_test_task(void *test) {
    static_cast<TransmitTest *>(test)->run();
    vTaskSuspend(nullptr);  // Its stack is static
}

}  // namespace

void transmit_test_start(const TransmitTestParts &parts) {
    static TransmitTest test(parts);
    static StaticTask_t task_memory;
    static StackType_t stack[kStackBytes];
    xTaskCreateStaticPinnedToCore(transmit_test_task, "rrc_tx_test", kStackBytes, &test, kPriority, stack, &task_memory,
                                  kCore);
}

}  // namespace rrc
