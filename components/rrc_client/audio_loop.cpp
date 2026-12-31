#include "audio_loop.h"

#include "dot_check.h"
#include "esp_timer.h"
#include "sdkconfig.h"

namespace rrc {
namespace {

constexpr BaseType_t kCore = 0;
// Above the engine and the network stack (17 and 18), whose bursts made it miss blocks. Below the SDIO link and the
// ESP timers (both 22)
constexpr UBaseType_t kPriority = 19;

constexpr uint32_t kWaitMs = 100;
// 100 ms of silence flows before the amplifier is turned on, so that it does not click
constexpr uint32_t kBlocksBeforeAmplifier = 100'000 / board_audio::kBlockUs;

}  // namespace

void AudioLoop::start(Connection *connection) {
    connection_ = connection;
    // A static stack: nothing to fail on
    task_ = xTaskCreateStaticPinnedToCore(task_entry, "rrc_audio", kStackBytes, this, kPriority, stack_,
                                          &task_memory_, kCore);
}

void AudioLoop::task_entry(void *loop) {
    static_cast<AudioLoop *>(loop)->run();
}

void AudioLoop::run() {
    board_audio::Block microphone;
    dot_check_run();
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
#if CONFIG_RRC_KEYING_TEST
            probe_.mic_block(esp_timer_get_time(), microphone);
#endif
#if CONFIG_RRC_TRANSMIT_TEST
            level_.add(microphone);
#endif
            if (connection_ != nullptr) {
                keep_microphone(microphone);
            }
        }
    }
}

void AudioLoop::fill_speaker(uint32_t blocks) {
    static constexpr board_audio::Block kSilence{};
    for (uint32_t i = 0; i < blocks; ++i) {
        board_audio::Block speaker;
        board_audio::Block radio;
        board_audio::Block pc;  // With a connection: the radio's sound, or through the listening filter
        const board_audio::Block *microphone = &kSilence;
        if (connection_ != nullptr) {
            microphone = &next_microphone();
            connection_->audio_block(*microphone, speaker, radio, pc);
        } else {
            speaker.fill(0);
            radio.fill(0);
            sidetone_.render(speaker, radio);
        }
        if (codec_.write(speaker) != ESP_OK) {
            errors_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
#if CONFIG_RRC_KEYING_TEST
        probe_.speaker_block(esp_timer_get_time(), speaker);
#endif
        // After the speaker has its block, so that USB cannot delay the sidetone
        usb_.block(connection_ != nullptr ? pc : radio);
        tap_.write(radio, *microphone, connection_ != nullptr && connection_->sends_microphone());
        if (!amplifier_on_ && ++written_ >= kBlocksBeforeAmplifier) {
            amplifier_on_ = codec_.set_amplifier(true) == ESP_OK;
            codec_.clear_counters();  // The start-up is over
        }
    }
}

// The oldest block makes room for the newest
void AudioLoop::keep_microphone(const board_audio::Block &block) {
    microphone_[(microphone_first_ + microphone_count_) % microphone_.size()] = block;
    if (microphone_count_ < microphone_.size()) {
        ++microphone_count_;
    } else {
        microphone_first_ = (microphone_first_ + 1) % microphone_.size();
    }
}

const board_audio::Block &AudioLoop::next_microphone() {
    static constexpr board_audio::Block kSilence{};
    if (microphone_count_ == 0) {
        return kSilence;
    }
    const board_audio::Block &block = microphone_[microphone_first_];
    microphone_first_ = (microphone_first_ + 1) % microphone_.size();
    --microphone_count_;
    return block;
}

}  // namespace rrc
