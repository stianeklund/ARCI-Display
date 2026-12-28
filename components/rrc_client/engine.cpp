#include "engine.h"

#include "engine_events.h"
#include "esp_check.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_ENGINE";

constexpr BaseType_t kCore = 0;
// Below lwIP (18) and the link to the C6, above the audio task
constexpr UBaseType_t kPriority = 17;

// The notification bits that came, after waiting at most `ticks` for one
uint32_t wait_for_events(TickType_t ticks) {
    uint32_t bits = 0;
    return xTaskNotifyWait(0, UINT32_MAX, &bits, ticks) == pdTRUE ? bits : 0;
}

}  // namespace

void Engine::apply_settings() {
    const CommonSettings common = settings_.common();
    if (keyer_.configure(keyer_settings(common, settings_.cw()))) {
        restart_ticks();
    }
    sidetone_.set_volume(common.sidetone_volume);
    sidetone_.set_pc_volume(common.sidetone_to_pc);
    if (connection_ != nullptr) {
        connection_->apply(common);
    }
}

// Another KEY jack: a tick at once, which sees the open contacts and arms the lines anew
void Engine::restart_ticks() {
    (void)latch_.take();  // Edges of before the change
    set_timer(false);
    after_ticks(runner_.start(esp_timer_get_time()));
}

esp_err_t Engine::start() {
    const KeyerSettings keying = keyer_settings(settings_.common(), settings_.cw());
    ESP_RETURN_ON_FALSE(keyer_.init(keying, *this), ESP_ERR_NO_MEM, TAG, "No memory for the keyer");

    esp_timer_create_args_t timer = {};
    timer.callback = on_timer;
    timer.arg = this;
    timer.name = "rrc_tick";
    timer.skip_unhandled_events = true;  // The schedule counts the time itself
    ESP_RETURN_ON_ERROR(esp_timer_create(&timer, &timer_), TAG, "Tick timer");

    // A static stack: nothing to fail on
    task_ = xTaskCreateStaticPinnedToCore(task_entry, "rrc_engine", kStackBytes, this, kPriority, stack_,
                                          &task_memory_, kCore);
    return inputs_.init(latch_, task_);
}

void Engine::run_with(Connection *connection) {
    connection_ = connection;
    notify_engine(task_, engine_event::kStart);
}

void Engine::stop_keying() {
    notify_engine(task_, engine_event::kKeyStop);
}

void Engine::task_entry(void *engine) {
    static_cast<Engine *>(engine)->run();
}

void Engine::on_timer(void *engine) {
    notify_engine(static_cast<Engine *>(engine)->task_, engine_event::kKey);
}

void Engine::run() {
    uint32_t pending = 0;
    while ((pending & engine_event::kStart) == 0) {
        pending |= wait_for_events(portMAX_DELAY);
    }
    pending &= ~engine_event::kStart;
    apply_settings();
    after_ticks(runner_.start(esp_timer_get_time()));

    while (true) {
        if (pending == 0) {
            pending = wait_for_events(portMAX_DELAY);
            wakes_.fetch_add(1, std::memory_order_relaxed);
        } else {
            pending |= wait_for_events(0);
        }
        // The keyer first, then one other thing: a tick waits for one datagram at most
        if ((pending & engine_event::kKeyStop) != 0) {
            pending &= ~engine_event::kKeyStop;
            keyer_.release();
        } else if ((pending & engine_event::kKey) != 0) {
            pending &= ~engine_event::kKey;
            tick_keyer();
        } else if ((pending & engine_event::kSettings) != 0) {
            pending &= ~engine_event::kSettings;
            apply_settings();
        } else {
            pending = connection_ != nullptr ? connection_->step(pending) : 0;
        }
    }
}

void Engine::tick_keyer() {
    const KeyLatch::Edges edges = latch_.take();
    report_closures(edges);  // Before the tick that starts the tone
    after_ticks(runner_.wake(esp_timer_get_time(), edges.lines, edges.closed));
}

void Engine::report_closures(const KeyLatch::Edges &edges) {
    const uint8_t closed = runner_.closures(edges.closed);
    for (size_t i = 0; i < kKeyLines; ++i) {
        if ((closed & line_bit(static_cast<KeyLine>(i))) != 0) {
            probe_.contact_closed(edges.us[i]);
        }
    }
}

void Engine::after_ticks(const TickSchedule::Due &due) {
    if (due.run > 0) {
        dropped_ticks_.fetch_add(due.dropped, std::memory_order_relaxed);
        probe_.engine_ticked(due);
    }
    set_timer(runner_.running());
}

// Only the engine task starts and stops the timer. A notification it sent just before a stop is harmless.
void Engine::set_timer(bool on) {
    if (on == timer_on_) {
        return;
    }
    timer_on_ = on;
    settings_.keying(on);  // No write to flash while somebody keys
    if (on) {
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_timer_start_periodic(timer_, TickSchedule::kPeriodUs));
    } else {
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_timer_stop(timer_));
        probe_.engine_rested();
    }
}

void Engine::tone_start(uint16_t hz, uint8_t db, uint16_t duration_ms) {
    sidetone_.start(hz, db, duration_ms);
    elements_.fetch_add(1, std::memory_order_relaxed);
    probe_.element_started(keyer_.now_ms(), esp_timer_get_time());
}

void Engine::tone_release(uint16_t release_ms) {
    sidetone_.release(release_ms);
}

void Engine::key_event(bool down, uint32_t tick_ms, const KeyEventWire &wire) {
    const bool sent = connection_ != nullptr && connection_->key_event(down, wire);
    const uint32_t index = key_events_.load(std::memory_order_relaxed);  // Only this task counts
    key_records_[index % kKeyRecords] = {.tick_ms = tick_ms, .down = down, .sent = sent};
    key_events_.store(index + 1, std::memory_order_release);
}

}  // namespace rrc
