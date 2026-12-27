#include <algorithm>
#include <cinttypes>
#include <optional>

#include "call_test.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "sdkconfig.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_CALL";

constexpr TickType_t kAskTicks = pdMS_TO_TICKS(2000);
constexpr uint32_t kAsksPerLine = 5;  // A line each 10 s
constexpr uint32_t kFirstCallAsks = CONFIG_RRC_CALL_TEST_MINUTES * 60 / 2;
constexpr uint32_t kSecondCallAsks = 60 / 2;
constexpr TickType_t kPauseTicks = pdMS_TO_TICKS(10'000);
constexpr TickType_t kHangUpTicks = pdMS_TO_TICKS(5000);
constexpr TickType_t kSnapshotTicks = pdMS_TO_TICKS(1000);

constexpr uint32_t kStackBytes = 4096;
constexpr UBaseType_t kPriority = 2;
constexpr BaseType_t kCore = 0;

// Over one call of the test
struct CallTotals {
    uint32_t asks_in_call = 0;  // Times it was in call when a question was due
    uint32_t asks = 0;
    uint32_t drops = 0;  // Times the call ended or PTT was released for silence
    uint32_t longest_gap_ms = 0;
};

class CallTest {
public:
    explicit CallTest(const CallTestParts &parts) : parts_(parts) {}

    void run() {
        ESP_LOGI(TAG, "call test: %d minutes, hang up, 10 s, call again for 1 minute", CONFIG_RRC_CALL_TEST_MINUTES);
        const CallTotals first = call(kFirstCallAsks);
        log_summary("first call", first);
        hang_up();
        vTaskDelay(kPauseTicks);
        const CallTotals second = call(kSecondCallAsks);
        hang_up();
        vTaskDelay(kHangUpTicks);
        log_summary("first call", first);
        log_summary("second call", second);
        log_line("call test done");
    }

private:
    CallTotals call(uint32_t asks) {
        CallTotals totals;
        if (!parts_.connection.request(Connection::Request::kConnect)) {
            ESP_LOGE(TAG, "the connect request was not taken");
        }
        bool was_well = false;
        TickType_t wake = xTaskGetTickCount();
        for (uint32_t ask = 1; ask <= asks; ++ask) {
            vTaskDelayUntil(&wake, kAskTicks);
            const ConnectionStatus status = parts_.connection.status();
            const bool in_call = status.state == ClientState::kInCall;
            const bool well = in_call && status.reason != ClientReason::kAudioLost;
            totals.drops += was_well && !well ? 1 : 0;
            was_well = well;
            ++totals.asks;
            if (in_call) {
                ++totals.asks_in_call;
                parts_.connection.ask_cat();
            }
            if (ask % kAsksPerLine == 0) {
                if (const auto gap = log_line("now")) {
                    totals.longest_gap_ms = std::max(totals.longest_gap_ms, *gap);
                }
            }
        }
        return totals;
    }

    void hang_up() {
        if (!parts_.connection.request(Connection::Request::kDisconnect)) {
            ESP_LOGE(TAG, "the disconnect request was not taken");
        }
    }

    // Returns the longest gap between frames since the line before
    std::optional<uint32_t> log_line(const char *what) {
        Connection::Snapshot snapshot;
        if (!parts_.connection.snapshot(snapshot, kSnapshotTicks)) {
            ESP_LOGE(TAG, "%s: the engine does not answer", what);
            return std::nullopt;
        }
        const ConnectionStatus status = parts_.connection.status();
        const Connection::Losses losses = parts_.connection.losses();
        const Connection::Tasks tasks = parts_.connection.tasks();
        const ReceiveStats &received = snapshot.received;
        const CatProbe::Counts &cat = snapshot.cat;
        ESP_LOGI(TAG,
                 "%s: state %s, reason %s, frames %" PRIu32 " lost %" PRIu32 " late %" PRIu32 " gap %" PRIu32
                 " ms%s, underruns %" PRIu32 ", CAT asked %" PRIu32 " answered %" PRIu32 " timeouts %" PRIu32
                 " bad %" PRIu32,
                 what, to_text(status.state), to_text(status.reason), received.frames, received.lost, received.late,
                 received.longest_gap_ms, received.keep_alive_only ? " (muted / keep-alive only)" : "",
                 parts_.codec.speaker_underruns(), cat.asked, cat.answered, cat.timeouts, cat.bad);
        ESP_LOGI(TAG,
                 "%s: engine wakes %" PRIu32 " dropped ticks %" PRIu32 ", overflows: datagram %" PRIu32 " CAT in %" PRIu32
                 " CAT out %" PRIu32 " log %" PRIu32 " event %" PRIu32 ", refused datagrams %" PRIu32
                 ", send errors %" PRIu32 ", internal RAM %u lowest %u, stack left: engine %u audio %u receive %u "
                 "CAT %u log %u test %u",
                 what, parts_.engine.wakes(), parts_.engine.dropped_ticks(), losses.datagram_overflows,
                 losses.cat_rx_overflows, losses.cat_tx_drops, losses.log_drops, losses.event_drops,
                 losses.datagram_refused, losses.send_errors,
                 static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                 static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
                 static_cast<unsigned>(uxTaskGetStackHighWaterMark(parts_.engine.task())),
                 static_cast<unsigned>(uxTaskGetStackHighWaterMark(parts_.audio)),
                 static_cast<unsigned>(uxTaskGetStackHighWaterMark(tasks.receive)),
                 static_cast<unsigned>(uxTaskGetStackHighWaterMark(tasks.cat)),
                 static_cast<unsigned>(uxTaskGetStackHighWaterMark(tasks.log)),
                 static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
        return received.longest_gap_ms;
    }

    void log_summary(const char *name, const CallTotals &totals) {
        ESP_LOGI(TAG,
                 "summary, %s: in call %" PRIu32 " of %" PRIu32 " s, dropped %" PRIu32 " times, longest gap %" PRIu32
                 " ms",
                 name, totals.asks_in_call * 2, totals.asks * 2, totals.drops, totals.longest_gap_ms);
        log_line(name);
    }

    CallTestParts parts_;
};

void call_test_task(void *test) {
    static_cast<CallTest *>(test)->run();
    vTaskSuspend(nullptr);  // Its stack is static
}

}  // namespace

void call_test_start(const CallTestParts &parts) {
    static CallTest test(parts);
    static StaticTask_t task_memory;
    static StackType_t stack[kStackBytes];
    xTaskCreateStaticPinnedToCore(call_test_task, "rrc_call_test", kStackBytes, &test, kPriority, stack, &task_memory,
                                  kCore);
}

}  // namespace rrc
