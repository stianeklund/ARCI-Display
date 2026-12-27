#include "board_audio.h"

#include <algorithm>

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "es8311_codec.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"

namespace board_audio {
namespace {

constexpr const char *TAG = "BOARD_AUDIO";

// Board schematic of the ESP32-P4-WIFI6
constexpr gpio_num_t kMclkPin = GPIO_NUM_13;
constexpr gpio_num_t kBclkPin = GPIO_NUM_12;
constexpr gpio_num_t kWsPin = GPIO_NUM_10;
constexpr gpio_num_t kDataOutPin = GPIO_NUM_9;  // To the codec
constexpr gpio_num_t kDataInPin = GPIO_NUM_11;  // From the codec
constexpr gpio_num_t kAmplifierPin = GPIO_NUM_53;  // Active high

// The codec library takes the address shifted left by one
static_assert((ES8311_CODEC_DEFAULT_ADDR >> 1) == 0x18);

constexpr uint16_t kMclkPerSample = 256;
constexpr float kMicGainDb = 24.0f;

// One buffer is being played and the others are the lead. Both directions get the same number.
constexpr uint32_t kDmaBuffers = kSpeakerLeadBlocks + 1;
// The driver makes a buffer longer if it is not a multiple of the 64 byte cache line
constexpr size_t kDmaBufferBytes = kBlockSamples * 2 * sizeof(int16_t);
static_assert(kDmaBufferBytes % 64 == 0);

constexpr uint32_t kWriteTimeoutMs = 10;

esp_err_t amplifier_init() {
    // Level first, so the pin is low from the moment it becomes an output
    ESP_RETURN_ON_ERROR(gpio_set_level(kAmplifierPin, 0), TAG, "Amplifier pin");
    gpio_config_t config = {};
    config.pin_bit_mask = 1ULL << kAmplifierPin;
    config.mode = GPIO_MODE_OUTPUT;
    return gpio_config(&config);
}

}  // namespace

bool IRAM_ATTR Codec::wake_from_isr() {
    BaseType_t woken = pdFALSE;
    const TaskHandle_t waiter = waiter_.load(std::memory_order_relaxed);
    if (waiter != nullptr) {
        vTaskNotifyGiveFromISR(waiter, &woken);
    }
    return woken == pdTRUE;
}

bool IRAM_ATTR Codec::on_block_sent(i2s_chan_handle_t, i2s_event_data_t *, void *codec) {
    Codec *self = static_cast<Codec *>(codec);
    self->free_blocks_.fetch_add(1, std::memory_order_relaxed);
    return self->wake_from_isr();
}

bool IRAM_ATTR Codec::on_block_received(i2s_chan_handle_t, i2s_event_data_t *, void *codec) {
    return static_cast<Codec *>(codec)->wake_from_isr();
}

// For these two the queue of finished buffers was full, so nobody wrote or read in time
bool IRAM_ATTR Codec::on_speaker_underrun(i2s_chan_handle_t, i2s_event_data_t *, void *codec) {
    static_cast<Codec *>(codec)->speaker_underruns_.fetch_add(1, std::memory_order_relaxed);
    return false;
}

bool IRAM_ATTR Codec::on_mic_overrun(i2s_chan_handle_t, i2s_event_data_t *, void *codec) {
    static_cast<Codec *>(codec)->mic_overruns_.fetch_add(1, std::memory_order_relaxed);
    return false;
}

esp_err_t Codec::set_amplifier(bool on) {
    return gpio_set_level(kAmplifierPin, on ? 1 : 0);
}

esp_err_t Codec::open(i2c_master_bus_handle_t i2c_bus, int volume_percent) {
    ESP_RETURN_ON_FALSE(i2c_bus != nullptr, ESP_ERR_INVALID_ARG, TAG, "No I2C bus");
    ESP_RETURN_ON_ERROR(amplifier_init(), TAG, "Amplifier");
    esp_err_t ret = open_i2s();
    if (ret == ESP_OK) {
        ret = open_codec(i2c_bus, volume_percent);
    }
    if (ret == ESP_OK) {
        ret = check_buffer_size();
    }
    if (ret != ESP_OK) {
        close();
    }
    return ret;
}

esp_err_t Codec::open_i2s() {
    i2s_chan_config_t channel_config = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel_config.dma_desc_num = kDmaBuffers;
    channel_config.dma_frame_num = kBlockSamples;
    channel_config.auto_clear_after_cb = true;  // Silence, not the old data, when nothing is written
    ESP_RETURN_ON_ERROR(i2s_new_channel(&channel_config, &tx_, &rx_), TAG, "I2S channels");

    const i2s_std_config_t std_config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRateHz),  // MCLK 256 x rate
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = kMclkPin,
            .bclk = kBclkPin,
            .ws = kWsPin,
            .dout = kDataOutPin,
            .din = kDataInPin,
            .invert_flags = {},
        },
    };
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(tx_, &std_config), TAG, "I2S TX");
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(rx_, &std_config), TAG, "I2S RX");

    // Only possible while the channel is not enabled
    i2s_event_callbacks_t rx_callbacks = {};
    rx_callbacks.on_recv = on_block_received;
    rx_callbacks.on_recv_q_ovf = on_mic_overrun;
    ESP_RETURN_ON_ERROR(i2s_channel_register_event_callback(rx_, &rx_callbacks, this), TAG, "RX callback");
    i2s_event_callbacks_t tx_callbacks = {};
    tx_callbacks.on_sent = on_block_sent;
    tx_callbacks.on_send_q_ovf = on_speaker_underrun;
    ESP_RETURN_ON_ERROR(i2s_channel_register_event_callback(tx_, &tx_callbacks, this), TAG, "TX callback");

    // The codec library disables the channels, sets the format again and enables them
    ESP_RETURN_ON_ERROR(i2s_channel_enable(tx_), TAG, "I2S TX enable");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(rx_), TAG, "I2S RX enable");
    return ESP_OK;
}

esp_err_t Codec::open_codec(i2c_master_bus_handle_t i2c_bus, int volume_percent) {
    audio_codec_i2c_cfg_t i2c_config = {};
    i2c_config.addr = ES8311_CODEC_DEFAULT_ADDR;
    i2c_config.bus_handle = i2c_bus;
    ctrl_ = audio_codec_new_i2c_ctrl(&i2c_config);
    ESP_RETURN_ON_FALSE(ctrl_ != nullptr, ESP_FAIL, TAG, "Codec I2C device");

    audio_codec_i2s_cfg_t i2s_config = {};
    i2s_config.port = I2S_NUM_0;
    i2s_config.rx_handle = rx_;
    i2s_config.tx_handle = tx_;
    data_ = audio_codec_new_i2s_data(&i2s_config);
    ESP_RETURN_ON_FALSE(data_ != nullptr, ESP_FAIL, TAG, "Codec I2S data");

    es8311_codec_cfg_t es8311_config = {};
    es8311_config.ctrl_if = ctrl_;
    es8311_config.codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH;
    es8311_config.pa_pin = -1;  // The amplifier is switched here, not by the library
    es8311_config.use_mclk = true;
    es8311_config.no_dac_ref = true;  // Both slots then carry the microphone
    es8311_config.mclk_div = kMclkPerSample;
    codec_ = es8311_codec_new(&es8311_config);
    ESP_RETURN_ON_FALSE(codec_ != nullptr, ESP_ERR_NOT_FOUND, TAG, "ES8311 does not answer");

    esp_codec_dev_cfg_t device_config = {};
    device_config.dev_type = ESP_CODEC_DEV_TYPE_IN_OUT;
    device_config.codec_if = codec_;
    device_config.data_if = data_;
    device_ = esp_codec_dev_new(&device_config);
    ESP_RETURN_ON_FALSE(device_ != nullptr, ESP_ERR_NO_MEM, TAG, "Codec device");

    esp_codec_dev_sample_info_t format = {};
    format.bits_per_sample = 16;
    format.channel = kSlots;
    format.sample_rate = kSampleRateHz;
    format.mclk_multiple = kMclkPerSample;
    ESP_RETURN_ON_FALSE(esp_codec_dev_open(device_, &format) == ESP_CODEC_DEV_OK, ESP_FAIL, TAG, "Codec open");
    ESP_RETURN_ON_FALSE(esp_codec_dev_set_out_vol(device_, volume_percent) == ESP_CODEC_DEV_OK, ESP_FAIL, TAG,
                        "Speaker volume");
    ESP_RETURN_ON_FALSE(esp_codec_dev_set_in_gain(device_, kMicGainDb) == ESP_CODEC_DEV_OK, ESP_FAIL, TAG,
                        "Microphone gain");
    return ESP_OK;
}

// A longer buffer than asked for would be a longer delay, and blocks that no longer line up with it
esp_err_t Codec::check_buffer_size() const {
    for (const i2s_chan_handle_t channel : {tx_, rx_}) {
        i2s_chan_info_t info = {};
        ESP_RETURN_ON_ERROR(i2s_channel_get_info(channel, &info), TAG, "Channel info");
        ESP_RETURN_ON_FALSE(info.total_dma_buf_size == kDmaBuffers * kDmaBufferBytes, ESP_ERR_INVALID_SIZE, TAG,
                            "DMA buffers hold %u bytes, not %u", static_cast<unsigned>(info.total_dma_buf_size),
                            static_cast<unsigned>(kDmaBuffers * kDmaBufferBytes));
    }
    return ESP_OK;
}

void Codec::close() {
    waiter_.store(nullptr);
    if (tx_ != nullptr) {
        set_amplifier(false);
    }
    if (device_ != nullptr) {
        esp_codec_dev_delete(device_);  // Closes it first, which disables the I2S channels
        device_ = nullptr;
    }
    if (codec_ != nullptr) {
        audio_codec_delete_codec_if(codec_);
        codec_ = nullptr;
    }
    if (data_ != nullptr) {
        audio_codec_delete_data_if(data_);
        data_ = nullptr;
    }
    if (ctrl_ != nullptr) {
        audio_codec_delete_ctrl_if(ctrl_);
        ctrl_ = nullptr;
    }
    for (i2s_chan_handle_t *channel : {&tx_, &rx_}) {
        if (*channel != nullptr) {
            // Only a disabled channel can be deleted. If it is disabled already, the driver just says so.
            i2s_channel_disable(*channel);
            i2s_del_channel(*channel);
            *channel = nullptr;
        }
    }
}

void Codec::start() {
    waiter_.store(xTaskGetCurrentTaskHandle());
}

uint32_t Codec::wait(uint32_t timeout_ms) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(timeout_ms));
    // The queue holds no more than the lead. Writing all of it restores the lead after a late wake.
    return std::min(free_blocks_.exchange(0, std::memory_order_relaxed), kSpeakerLeadBlocks);
}

esp_err_t Codec::write(const Block &block) {
    for (size_t i = 0; i < kBlockSamples; ++i) {
        speaker_frames_[i * kSlots] = block[i];
        speaker_frames_[i * kSlots + 1] = block[i];
    }
    size_t written = 0;
    return i2s_channel_write(tx_, speaker_frames_.data(), sizeof(speaker_frames_), &written, kWriteTimeoutMs);
}

bool Codec::read(Block &block) {
    size_t got = 0;
    if (i2s_channel_read(rx_, mic_frames_.data(), sizeof(mic_frames_), &got, 0) != ESP_OK ||
        got != sizeof(mic_frames_)) {
        return false;
    }
    for (size_t i = 0; i < kBlockSamples; ++i) {
        block[i] = mic_frames_[i * kSlots];  // Left slot
    }
    return true;
}

void Codec::clear_counters() {
    mic_overruns_.store(0, std::memory_order_relaxed);
    speaker_underruns_.store(0, std::memory_order_relaxed);
}

}  // namespace board_audio
