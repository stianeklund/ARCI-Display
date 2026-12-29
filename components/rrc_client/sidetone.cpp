#include "sidetone.h"

#include <algorithm>
#include <new>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "gain_ramp.h"

extern "C" {
#include "audio/tone_voice.h"
}

namespace rrc {
namespace {

// OpenRRC's tones run at the codec's rate, past the converter of the call's sound
constexpr uint32_t kRateKhz = board_audio::kSampleRateHz / 1000;
static_assert(kRateKhz * 1000 == board_audio::kSampleRateHz);
static_assert(kRateKhz * TONE_RAMP_MS <= UINT8_MAX);  // OpenRRC counts a ramp in one byte

// A mutex has priority inheritance, unlike a binary semaphore
class Lock {
public:
    explicit Lock(SemaphoreHandle_t mutex) : mutex_(mutex) { xSemaphoreTake(mutex_, portMAX_DELAY); }
    ~Lock() { xSemaphoreGive(mutex_); }
    Lock(const Lock &) = delete;
    Lock &operator=(const Lock &) = delete;

private:
    SemaphoreHandle_t mutex_;
};

}  // namespace

struct Sidetone::State {
    tone_voices voices;
    GainRamp volume;
    StaticSemaphore_t mutex_memory;
    SemaphoreHandle_t mutex;

    // No tone, and a volume that stays: the next samples are silence and change nothing
    bool quiet() const { return !voices.local_active && !voices.remote_active && volume.settled(); }
};

Sidetone::Sidetone() = default;
Sidetone::~Sidetone() = default;

bool Sidetone::init() {
    state_.reset(new (std::nothrow) State{});
    if (!state_) {
        return false;
    }
    tone_voices_init(&state_->voices);
    state_->voices.rate_khz = kRateKhz;
    state_->mutex = xSemaphoreCreateMutexStatic(&state_->mutex_memory);
    return true;
}

void Sidetone::set_volume(uint8_t step) {
    const Lock lock(state_->mutex);
    state_->volume.aim(volume_gain(step));
}

void Sidetone::start(uint16_t hz, uint8_t db, uint16_t duration_ms) {
    const audio_tone_note note = {.freq_hz = hz, .level_db = db, .duration_ms = duration_ms};
    const Lock lock(state_->mutex);
    tone_voices_start(&state_->voices, TONE_SLOT_LOCAL, &note, 1);
}

void Sidetone::release(uint16_t release_ms) {
    const Lock lock(state_->mutex);
    tone_voices_release(&state_->voices, TONE_SLOT_LOCAL, release_ms);
}

void Sidetone::render(board_audio::Block &block) {
    const Lock lock(state_->mutex);
    if (state_->quiet()) {
        block.fill(0);
        return state_->to_pc;
    }
    for (int16_t &sample : block) {
        audio_tone_mix mix = {};
        tone_voices_step(&state_->voices, &mix);
        sample = static_cast<int16_t>((mix.local >> 16) * state_->volume.next() >> 15);  // From Q31
    }
}

void Sidetone::render_tone(std::span<ToneSample> samples) {
    const Lock lock(state_->mutex);
    if (state_->quiet()) {
        std::ranges::fill(samples, ToneSample{.active = false, .to_pc = state_->to_pc, .level = 0});
        return;
    }
    for (ToneSample &sample : samples) {
        audio_tone_mix mix = {};
        tone_voices_step(&state_->voices, &mix);
        const int64_t level = static_cast<int64_t>(mix.local) * state_->volume.next() >> 15;
        // A tone that is off leaves the radio's sound where it is
        sample = {.active = mix.local_active && !state_->volume.silent(), .level = static_cast<int32_t>(level)};
    }
}

}  // namespace rrc
