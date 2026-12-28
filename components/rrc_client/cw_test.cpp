#include <algorithm>
#include <array>
#include <cinttypes>

#include "contact_input.h"
#include "cw_sequence.h"
#include "cw_test.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "key_inputs.h"
#include "sdkconfig.h"
#include "simulated_contact.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_CW";

// The BOOT button of the board, pressed is GND. It is not the PTT contact in this build
constexpr gpio_num_t kButtonPin = GPIO_NUM_35;
static_assert(CONFIG_RRC_PTT_PIN != int{kButtonPin} && kDotPin != kButtonPin && kDashPin != kButtonPin &&
                  kStraightKeyPin != kButtonPin,
              "The CW test has the BOOT button: the contacts need other pins");
constexpr uint32_t kButtonHoldMs = 30;
constexpr uint32_t kButtonBit = 1;

constexpr TickType_t kTestTicks = pdMS_TO_TICKS(CONFIG_RRC_CW_TEST_MINUTES * 60 * 1000);
constexpr TickType_t kStateTicks = pdMS_TO_TICKS(5000);
constexpr TickType_t kHangUpTicks = pdMS_TO_TICKS(5000);
constexpr TickType_t kTailTicks = pdMS_TO_TICKS(500);  // For the end of the last element

constexpr uint32_t kStackBytes = 4096;
constexpr UBaseType_t kPriority = 15;  // Its contact changes are the sequence's timing: below engine and audio
constexpr BaseType_t kCore = 0;

static_assert(CwSequence::kMaxKeyEdges <= Engine::kKeyRecords);

// Whatever ends a sequence, the contacts are open after it
class OpenContactsAtEnd {
public:
    OpenContactsAtEnd() = default;
    OpenContactsAtEnd(const OpenContactsAtEnd &) = delete;
    OpenContactsAtEnd &operator=(const OpenContactsAtEnd &) = delete;
    ~OpenContactsAtEnd() {
        for (const gpio_num_t pin : {kDotPin, kDashPin, kStraightKeyPin}) {
            set_contact(pin, false);
        }
    }
};

// Ticks from now until `tick`, 0 or less once it is there. The count of ticks wraps
int32_t ticks_until(TickType_t tick) {
    return static_cast<int32_t>(tick - xTaskGetTickCount());
}

bool reached(TickType_t tick) {
    return ticks_until(tick) <= 0;
}

class CwTest {
public:
    explicit CwTest(const CwTestParts &parts) : parts_(parts) {}

    void run() {
        ESP_LOGI(TAG, "CW test: %d minutes. Each press of BOOT sends \"VVV TEST\" by paddle, 2 s, \"TEST\" by straight key, "
                 "at %d wpm; a press meanwhile stops it",
                 CONFIG_RRC_CW_TEST_MINUTES, CONFIG_RRC_KEYER_SPEED_WPM);
        if (start_button() != ESP_OK) {
            ESP_LOGE(TAG, "no BOOT button: nothing is sent");
        }
        if (!parts_.connection.request(Connection::Request::kConnect)) {
            ESP_LOGE(TAG, "the connect request was not taken");
        }
        const TickType_t end = xTaskGetTickCount() + kTestTicks;
        TickType_t state_due = xTaskGetTickCount() + kStateTicks;
        while (!reached(end)) {
            if (wait_for_press(ticks_until(state_due) < ticks_until(end) ? state_due : end)) {
                if (call_up()) {
                    send_sequence(end);
                } else {
                    ESP_LOGW(TAG, "BOOT: no call, nothing sent");
                }
            }
            if (reached(state_due)) {
                log_state();
                state_due = xTaskGetTickCount() + kStateTicks;
            }
        }
        if (!parts_.connection.request(Connection::Request::kDisconnect)) {
            ESP_LOGE(TAG, "the disconnect request was not taken");
        }
        vTaskDelay(kHangUpTicks);
        log_state();
        ESP_LOGI(TAG, "CW test done: hung up, no more calls, BOOT does nothing");
    }

private:
    esp_err_t start_button() {
        gpio_config_t config = {};
        config.pin_bit_mask = 1ULL << kButtonPin;
        config.mode = GPIO_MODE_INPUT;
        config.pull_up_en = GPIO_PULLUP_ENABLE;
        ESP_RETURN_ON_ERROR(gpio_config(&config), TAG, "BOOT pin");
        return button_.init({.pin = kButtonPin,
                             .task = xTaskGetCurrentTaskHandle(),
                             .wake_bits = kButtonBit,
                             .hold_ms = kButtonHoldMs});
    }

    // Sleeps until `until`. True at once for a new press of the button
    bool wait_for_press(TickType_t until) {
        for (int32_t left = ticks_until(until); left > 0; left = ticks_until(until)) {
            uint32_t bits = 0;
            if (xTaskNotifyWait(0, UINT32_MAX, &bits, static_cast<TickType_t>(left)) != pdTRUE) {
                continue;
            }
            const bool was = pressed_;
            pressed_ = button_.update();
            if (pressed_ && !was) {
                return true;
            }
        }
        return false;
    }

    bool call_up() const {
        const ConnectionStatus status = parts_.connection.status();
        return status.state == ClientState::kInCall && status.reason != ClientReason::kAudioLost;
    }

    void log_state() const {
        const ConnectionStatus status = parts_.connection.status();
        ESP_LOGI(TAG, "call state %s, reason %s", to_text(status.state), to_text(status.reason));
    }

    // Null if the sequence ran to its end, else what stopped it
    const char *key_sequence(TickType_t end) {
        const OpenContactsAtEnd open_at_end;
        const TickType_t start = xTaskGetTickCount();
        for (const CwContact &contact : sequence_.contacts()) {
            const TickType_t due = start + pdMS_TO_TICKS(contact.ms);
            if (wait_for_press(due)) {
                return "stopped by BOOT";
            }
            if (!call_up()) {
                return "stopped: the call is not there";
            }
            if (reached(end)) {
                return "stopped: the test is over";
            }
            set_contact(line_pin(contact.line), contact.closed);
        }
        return nullptr;
    }

    void send_sequence(TickType_t end) {
        ++number_;
        ESP_LOGI(TAG, "sequence %" PRIu32 " starts", number_);
        const uint32_t first = parts_.engine.key_events();
        const char *stopped = key_sequence(end);
        if (stopped != nullptr) {
            parts_.engine.stop_keying();  // The contacts are open: this ends the element at once
        }
        (void)wait_for_press(xTaskGetTickCount() + kTailTicks);  // A press now has nothing left to stop
        report(first, stopped);
    }

    void report(uint32_t first, const char *stopped) const {
        const uint32_t events = parts_.engine.key_events() - first;
        std::array<CwEdge, CwSequence::kMaxKeyEdges> edges{};
        const size_t count = std::min<size_t>(events, edges.size());
        uint32_t sent = 0;
        for (size_t i = 0; i < count; ++i) {
            const Engine::KeyRecord record = parts_.engine.key_record(first + i);
            edges[i] = {.ms = record.tick_ms, .down = record.down};
            sent += record.sent ? 1 : 0;
        }
        // The key-up that a stop forces is not one of the sequence's
        const size_t compared = stopped != nullptr && count > 0 ? count - 1 : count;
        const CwTiming timing = cw_timing(sequence_.key(), {edges.data(), compared});
        ESP_LOGI(TAG,
                 "sequence %" PRIu32 " %s: %" PRIu32 " key events of %zu, %" PRIu32
                 " sent to the radio unit, largest timing error %" PRIu32 " ms%s",
                 number_, stopped != nullptr ? stopped : "ends", events, sequence_.key().size(), sent, timing.largest_ms,
                 timing.in_order ? "" : "  <-- NOT THE SEQUENCE");
    }

    CwTestParts parts_;
    ContactInput button_;
    const CwSequence sequence_{CONFIG_RRC_KEYER_SPEED_WPM};
    bool pressed_ = true;  // Until seen open: a button held at start does not send
    uint32_t number_ = 0;
};

void cw_test_task(void *test) {
    static_cast<CwTest *>(test)->run();
    vTaskSuspend(nullptr);  // Its stack is static
}

}  // namespace

void cw_test_start(const CwTestParts &parts) {
    static CwTest test(parts);
    static StaticTask_t task_memory;
    static StackType_t stack[kStackBytes];
    xTaskCreateStaticPinnedToCore(cw_test_task, "rrc_cw_test", kStackBytes, &test, kPriority, stack, &task_memory,
                                  kCore);
}

}  // namespace rrc
