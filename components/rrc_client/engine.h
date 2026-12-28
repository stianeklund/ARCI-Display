#pragma once

#include <array>
#include <atomic>

#include "connection.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "key_inputs.h"
#include "key_latch.h"
#include "keyer.h"
#include "keyer_runner.h"
#include "keying_probe.h"
#include "settings_store.h"
#include "sidetone.h"
#include "start_check.h"

namespace rrc {

// The engine task: the only user of the keyer and of the connection's Session. It sleeps until something happens
// (engine_events.h), and while somebody keys a 1 ms timer wakes it for each tick.
class Engine final : private KeyerOutput {
public:
    Engine(Sidetone &sidetone, KeyingProbe &probe, SettingsStore &settings)
        : sidetone_(sidetone), probe_(probe), settings_(settings) {}
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    // Sets up the key pins and the task, which waits for run_with()
    esp_err_t start();
    // The engine then runs for good, with the connection or, with nullptr, for the local keying alone
    void run_with(Connection *connection);

    Keyer &keyer() { return keyer_; }
    // Any task: ends what is being keyed, at once. A contact that is closed then must open first
    void stop_keying();

    TaskHandle_t task() const { return task_; }
    uint32_t dropped_ticks() const { return dropped_ticks_.load(std::memory_order_relaxed); }
    // Times the task woke up
    uint32_t wakes() const { return wakes_.load(std::memory_order_relaxed); }
    // Sidetone elements started
    uint32_t elements() const { return elements_.load(std::memory_order_relaxed); }
    // Key events for the radio site, which the connection sends if it may transmit
    uint32_t key_events() const { return key_events_.load(std::memory_order_acquire); }

    struct KeyRecord {
        uint32_t tick_ms = 0;
        bool down = false;
        bool sent = false;  // Handed to the radio link
    };
    static constexpr uint32_t kKeyRecords = 64;
    // Event number `index`, counted from 0 at the start. Only the latest kKeyRecords are there, and it is for a test
    // that reads while nobody keys
    KeyRecord key_record(uint32_t index) const { return key_records_[index % kKeyRecords]; }

private:
    static constexpr uint32_t kStackBytes = 6144;  // SIP messages are read and built on it

    static void task_entry(void *engine);
    static void on_timer(void *engine);
    void run();
    void apply_settings();
    void restart_ticks();
    void check_contacts();
    void after_check(const StartCheck::Result &result);
    void start_keying();
    void tick_keyer();
    void report_closures(const KeyLatch::Edges &edges);
    void after_ticks(const TickSchedule::Due &due);
    void set_timer(bool on);

    void tone_start(uint16_t hz, uint8_t db, uint16_t duration_ms) override;
    void tone_release(uint16_t release_ms) override;
    void key_event(bool down, uint32_t tick_ms, const KeyEventWire &wire) override;

    Sidetone &sidetone_;
    KeyingProbe &probe_;
    SettingsStore &settings_;
    Connection *connection_ = nullptr;  // Set before the start notification
    KeyLatch latch_;
    KeyInputs inputs_;
    Keyer keyer_;
    KeyerRunner runner_{keyer_, inputs_};
    StartCheck check_{inputs_};  // Until it passed, the runner does not start and nothing transmits
    esp_timer_handle_t check_timer_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
    bool timer_on_ = false;
    TaskHandle_t task_ = nullptr;
    std::atomic<uint32_t> dropped_ticks_{0};
    std::atomic<uint32_t> wakes_{0};
    std::atomic<uint32_t> elements_{0};
    std::atomic<uint32_t> key_events_{0};  // Counted after its record is written
    std::array<KeyRecord, kKeyRecords> key_records_{};
    StaticTask_t task_memory_{};
    StackType_t stack_[kStackBytes]{};
};

}  // namespace rrc
