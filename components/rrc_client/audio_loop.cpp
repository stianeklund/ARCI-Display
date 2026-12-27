#include "audio_loop.h"

#include "esp_timer.h"

namespace rrc {
namespace {

constexpr BaseType_t kCore = 0;
constexpr UBaseType_t kPriority = 16;  // Below the engine

constexpr uint32_t kWaitMs = 100;
// 100 ms of silence flows before the amplifier is turned on, so that it does not click
constexpr uint32_t kBlocksBeforeAmplifier = 100'000 / board_audio::kBlockUs;

}  // namespace

void AudioLoop::start() {
    // A static stack: nothing to fail on
    task_ = xTaskCreateStaticPinnedToCore(task_entry, "rrc_audio", kStackBytes, this, kPriority, stack_,
                                          &task_memory_, kCore);
}

void AudioLoop::task_entry(void *loop) {
    static_cast<AudioLoop *>(loop)->run();
}

void AudioLoop::run() {
    board_audio::Block microphone;
    codec_.start();
    TickType_t last_block = xTaskGetTickCount();
    while (true) {
        const uint32_t blocks = codec_.wait(kWaitMs);
        if (blocks > 0) {
            last_block = xTaskGetTickCount();
            fill_speaker(blocks);
        } else if (xTaskGetTickCount() - last_block >= pdMS_TO_TICKS(kWaitMs)) {
            errors_.fetch_add(1, std::memory_order_relaxed);
            last_block = xTaskGetTickCount();
        }
        while (codec_.read(microphone)) {
            probe_.mic_block(esp_timer_get_time(), microphone);
        }
    }
}

void AudioLoop::fill_speaker(uint32_t blocks) {
    board_audio::Block speaker;
    for (uint32_t i = 0; i < blocks; ++i) {
        sidetone_.render(speaker);
        if (codec_.write(speaker) != ESP_OK) {
            errors_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        probe_.speaker_block(esp_timer_get_time(), speaker);
        if (!amplifier_on_ && ++written_ >= kBlocksBeforeAmplifier) {
            amplifier_on_ = codec_.set_amplifier(true) == ESP_OK;
            codec_.clear_counters();  // The start-up is over
        }
    }
}

}  // namespace rrc
