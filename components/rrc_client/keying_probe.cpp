#include "keying_probe.h"

#include <algorithm>
#include <atomic>
#include <cinttypes>
#include <new>

#include "delay_histogram.h"
#include "delay_meter.h"
#include "element_clock.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "sdkconfig.h"
#include "spread.h"

namespace rrc {
namespace {

constexpr const char *TAG = "KEYING";

// Time the task has run, in us. 0 without run-time statistics
uint32_t run_time_us(TaskHandle_t task) {
#if CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS && CONFIG_FREERTOS_USE_TRACE_FACILITY
    TaskStatus_t status;
    vTaskGetInfo(task, &status, pdFALSE, eRunning);  // Neither the stack nor the state is looked up
    return static_cast<uint32_t>(status.ulRunTimeCounter);
#else
    return 0;
#endif
}

struct Stats {
    Spread to_sound_us;
    DelayHistogram to_sound_bins;
    Spread to_block_us;
    Spread evenness_us;
    uint32_t elements = 0;
    DelayMeter::Rejected rejected;
    int32_t tone_peak = 0;
    uint32_t engine_wakes = 0;
    uint32_t late_max_us = 0;
    uint32_t caught_up = 0;
    uint32_t dropped = 0;
    uint32_t key_events = 0;
    uint32_t speaker_underruns = 0;
    uint32_t mic_overruns = 0;

    void merge(const Stats &other) {
        to_sound_us.merge(other.to_sound_us);
        to_sound_bins.merge(other.to_sound_bins);
        to_block_us.merge(other.to_block_us);
        evenness_us.merge(other.evenness_us);
        elements += other.elements;
        rejected.too_early += other.rejected.too_early;
        rejected.too_late += other.rejected.too_late;
        rejected.not_heard += other.rejected.not_heard;
        tone_peak = std::max(tone_peak, other.tone_peak);
        engine_wakes += other.engine_wakes;
        late_max_us = std::max(late_max_us, other.late_max_us);
        caught_up += other.caught_up;
        dropped += other.dropped;
        key_events += other.key_events;
        speaker_underruns += other.speaker_underruns;
        mic_overruns += other.mic_overruns;
    }
};

class CriticalSection {
public:
    explicit CriticalSection(portMUX_TYPE &mux) : mux_(mux) { portENTER_CRITICAL(&mux_); }
    ~CriticalSection() { portEXIT_CRITICAL(&mux_); }
    CriticalSection(const CriticalSection &) = delete;
    CriticalSection &operator=(const CriticalSection &) = delete;

private:
    portMUX_TYPE &mux_;
};

void log_spread(const char *period, const char *what, const Spread &spread) {
    ESP_LOGI(TAG, "%s %s: n %" PRIu32 ", min/avg/max %" PRId32 "/%" PRId32 "/%" PRId32 " us", period, what,
             spread.count, spread.min, spread.avg(), spread.max);
}

void log_stats(const char *period, const Stats &stats) {
    const Spread &sound = stats.to_sound_us;
    const std::optional<uint32_t> median_ms = stats.to_sound_bins.median_ms();
    ESP_LOGI(TAG, "%s contact to sound: n %" PRIu32 ", min/avg/max %" PRId32 "/%" PRId32 "/%" PRId32 " us, median %" PRId32 " ms",
             period, sound.count, sound.min, sound.avg(), sound.max,
             median_ms ? static_cast<int32_t>(*median_ms) : -1);
    log_spread(period, "contact to block", stats.to_block_us);
    log_spread(period, "element start off keyer time", stats.evenness_us);
    ESP_LOGI(TAG,
             "%s elements %" PRIu32 ", key events %" PRIu32 ", engine wake-ups %" PRIu32 ", ticks late max %" PRIu32
             " us, caught up %" PRIu32 ", dropped %" PRIu32 ", speaker underruns %" PRIu32 ", mic overruns %" PRIu32,
             period, stats.elements, stats.key_events, stats.engine_wakes, stats.late_max_us, stats.caught_up,
             stats.dropped, stats.speaker_underruns, stats.mic_overruns);
    ESP_LOGI(TAG,
             "%s contact to sound rejected: too early %" PRIu32 ", too late %" PRIu32 ", never over threshold %" PRIu32
             "; highest mic level while the tone sounded %" PRId32,
             period, stats.rejected.too_early, stats.rejected.too_late, stats.rejected.not_heard, stats.tone_peak);
}

}  // namespace

struct KeyingProbe::State {
    // From the engine task to the audio task
    std::atomic<uint32_t> quiet{0};
    std::atomic<uint32_t> edge_pending{0};
    std::atomic<uint32_t> edge_us{0};

    // Engine task only
    ElementClock clock;

    // Audio task only
    DelayMeter meter;
    DelayMeter::Rejected meter_rejected;

    // Written by the meter's task, read by the report
    std::atomic<int32_t> noise_floor{0};
    std::atomic<int32_t> threshold{0};

    portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    Stats interval;  // Under mux

    // Report task only
    Stats total;
    ClientStatus seen;
    int64_t seen_us = 0;
    uint32_t engine_run_us = 0;
    uint32_t audio_run_us = 0;

    void count_microphone();
};

void KeyingProbe::State::count_microphone() {
    const DelayMeter::Rejected now = meter.rejected();
    const int32_t peak = meter.take_tone_peak();
    const CriticalSection lock(mux);
    interval.rejected.too_early += now.too_early - meter_rejected.too_early;
    interval.rejected.too_late += now.too_late - meter_rejected.too_late;
    interval.rejected.not_heard += now.not_heard - meter_rejected.not_heard;
    interval.tone_peak = std::max(interval.tone_peak, peak);
    meter_rejected = now;
}

esp_err_t KeyingProbe::start() {
    state_ = new (std::nothrow) State;
    ESP_RETURN_ON_FALSE(state_ != nullptr, ESP_ERR_NO_MEM, TAG, "No memory");
    return ESP_OK;
}

void KeyingProbe::contact_closed(uint32_t edge_us) {
    State &state = *state_;
    if (state.quiet.load(std::memory_order_relaxed) != 0 && state.edge_pending.load(std::memory_order_relaxed) == 0) {
        state.edge_us.store(edge_us, std::memory_order_relaxed);
        state.edge_pending.store(1, std::memory_order_release);
    }
}

void KeyingProbe::engine_ticked(const TickSchedule::Due &due) {
    const CriticalSection lock(state_->mux);
    state_->interval.late_max_us = std::max(state_->interval.late_max_us, due.late_us);
    state_->interval.caught_up += due.run - 1;
}

void KeyingProbe::engine_rested() {
    state_->clock.reset();
}

void KeyingProbe::element_started(uint32_t tick_ms, int64_t now_us) {
    const std::optional<int32_t> deviation_us = state_->clock.start(tick_ms, now_us);
    const CriticalSection lock(state_->mux);
    ++state_->interval.elements;
    if (deviation_us) {
        state_->interval.evenness_us.add(*deviation_us);
    }
}

void KeyingProbe::speaker_block(int64_t now_us, const board_audio::Block &block) {
    State &state = *state_;
    if (state.edge_pending.load(std::memory_order_acquire) != 0) {
        state.quiet.store(0, std::memory_order_relaxed);
        state.meter.edge(state.edge_us.load(std::memory_order_relaxed));
        state.edge_pending.store(0, std::memory_order_relaxed);
    }
    const bool silent = std::all_of(block.begin(), block.end(), [](int16_t sample) { return sample == 0; });
    const std::optional<uint32_t> delay_us = state.meter.speaker(static_cast<uint32_t>(now_us), silent);
    state.quiet.store(state.meter.quiet() ? 1 : 0, std::memory_order_relaxed);
    if (delay_us) {
        const CriticalSection lock(state.mux);
        state.interval.to_block_us.add(static_cast<int32_t>(*delay_us));
    }
}

void KeyingProbe::mic_block(int64_t now_us, const board_audio::Block &block) {
    State &state = *state_;
    const std::optional<uint32_t> delay_us = state.meter.microphone(static_cast<uint32_t>(now_us), block);
    if (delay_us) {
        const CriticalSection lock(state.mux);
        state.interval.to_sound_us.add(static_cast<int32_t>(*delay_us));
        state.interval.to_sound_bins.add(static_cast<int32_t>(*delay_us));
    }
    state.count_microphone();
    state.noise_floor.store(state.meter.noise_floor(), std::memory_order_relaxed);
    state.threshold.store(state.meter.threshold(), std::memory_order_relaxed);
}

void KeyingProbe::report(const ClientStatus &status) {
    State &state = *state_;
    Stats interval;
    {
        const CriticalSection lock(state.mux);
        interval = state.interval;
        state.interval = {};
    }
    interval.dropped = status.dropped_ticks - state.seen.dropped_ticks;
    interval.key_events = status.key_events - state.seen.key_events;
    interval.speaker_underruns = status.speaker_underruns - state.seen.speaker_underruns;
    interval.mic_overruns = status.mic_overruns - state.seen.mic_overruns;
    interval.engine_wakes = status.engine_wakes - state.seen.engine_wakes;
    state.seen = status;
    state.total.merge(interval);

    log_stats("10 s:", interval);
    log_stats("total:", state.total);
    ESP_LOGI(TAG,
             "mic noise %" PRId32 ", threshold %" PRId32 "; stack free: engine %u, audio %u bytes; "
             "internal RAM free %u, lowest %u bytes",
             state.noise_floor.load(std::memory_order_relaxed), state.threshold.load(std::memory_order_relaxed),
             static_cast<unsigned>(uxTaskGetStackHighWaterMark(status.engine)),
             static_cast<unsigned>(uxTaskGetStackHighWaterMark(status.audio)),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));

    const int64_t now_us = esp_timer_get_time();
    const uint32_t engine_us = run_time_us(status.engine);
    const uint32_t audio_us = run_time_us(status.audio);
    const auto span_us = static_cast<float>(now_us - state.seen_us);
    if (engine_us != 0 || audio_us != 0) {
        // The first interval counts from boot
        ESP_LOGI(TAG, "10 s: share of one core: engine %.2f %%, audio %.2f %%",
                 100.0f * static_cast<float>(engine_us - state.engine_run_us) / span_us,
                 100.0f * static_cast<float>(audio_us - state.audio_run_us) / span_us);
    }
    state.seen_us = now_us;
    state.engine_run_us = engine_us;
    state.audio_run_us = audio_us;
}

}  // namespace rrc
