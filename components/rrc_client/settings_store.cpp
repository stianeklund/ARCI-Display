#include "settings_store.h"

#include <algorithm>
#include <optional>

#include "engine_events.h"
#include "esp_log.h"
#include "esp_timer.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_STORE";
constexpr const char *kNamespace = "rrc";
constexpr std::array<const char *, SettingsBook::kBlobs> kKeys = {"common", "prof0", "prof1",
                                                                  "prof2",  "prof3", "prof4"};

constexpr BaseType_t kCore = 0;
constexpr UBaseType_t kPriority = 2;

// Notification bits of the writer
constexpr uint32_t kChanged = 1u << 0;
constexpr uint32_t kActivity = 1u << 1;  // PTT or keying started or ended
constexpr uint32_t kMicGain = 1u << 2;

constexpr uint8_t kMinRadioWpm = 4;
constexpr uint8_t kMaxRadioWpm = 60;
constexpr uint8_t kMinKeyerWpm = 10;
constexpr uint8_t kMaxKeyerWpm = 40;
constexpr uint16_t kMinPitchHz = 300;
constexpr uint16_t kMaxPitchHz = 1200;

class Lock {
public:
    explicit Lock(SemaphoreHandle_t mutex) : mutex_(mutex) { xSemaphoreTake(mutex_, portMAX_DELAY); }
    ~Lock() { xSemaphoreGive(mutex_); }
    Lock(const Lock &) = delete;
    Lock &operator=(const Lock &) = delete;

private:
    SemaphoreHandle_t mutex_;
};

uint32_t now_ms() {
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

uint32_t packed(SettingsStore::Cw cw) {
    return static_cast<uint32_t>(cw.speed_wpm) << 16 | cw.pitch_hz;
}

esp_err_t error_of(SettingsResult result) {
    switch (result) {
    case SettingsResult::kOk:
        return ESP_OK;
    case SettingsResult::kInvalid:
        return ESP_ERR_INVALID_ARG;
    case SettingsResult::kInUse:
        return ESP_ERR_INVALID_STATE;
    }
    return ESP_FAIL;
}

}  // namespace

SettingsStore::SettingsStore(const SettingsData &defaults, Cw cw)
    : mutex_(xSemaphoreCreateMutexStatic(&mutex_memory_)), book_(defaults), cw_(packed(cw)) {}

void SettingsStore::load() {
    esp_err_t ret = nvs_open(kNamespace, NVS_READWRITE, &nvs_);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Settings are not kept: %s", esp_err_to_name(ret));
        nvs_ = 0;
        return;
    }
    const Lock lock(mutex_);
    for (size_t blob = 0; blob < SettingsBook::kBlobs; ++blob) {
        std::array<uint8_t, kReadMax> bytes;
        size_t length = bytes.size();
        ret = nvs_get_blob(nvs_, kKeys[blob], bytes.data(), &length);
        if (ret == ESP_OK) {
            book_.load(blob, std::span(bytes).first(length));
        } else if (ret != ESP_ERR_NVS_NOT_FOUND) {
            ESP_LOGW(TAG, "%s not read, the default holds: %s", kKeys[blob], esp_err_to_name(ret));
        }
    }
}

void SettingsStore::start(board_audio::Codec &codec) {
    codec_ = &codec;
    // A static stack: nothing to fail on
    writer_.store(xTaskCreateStaticPinnedToCore(task_entry, "rrc_store", kStackBytes, this, kPriority, stack_,
                                                &task_memory_, kCore));
}

CommonSettings SettingsStore::common() const {
    const Lock lock(mutex_);
    return book_.data().common;
}

SettingsStore::Cw SettingsStore::cw() const {
    const uint32_t cw = cw_.load();
    return {.speed_wpm = static_cast<uint8_t>(cw >> 16), .pitch_hz = static_cast<uint16_t>(cw)};
}

Profile SettingsStore::read_profile(size_t index) const {
    const Lock lock(mutex_);
    return book_.read_profile(index);
}

bool SettingsStore::profile_set() const {
    const Lock lock(mutex_);
    return book_.profile_set();
}

bool SettingsStore::fill(ClientSettings &settings) const {
    const Lock lock(mutex_);
    return book_.fill(settings);
}

esp_err_t SettingsStore::set(Setting setting, int value) {
    bool changed = false;
    {
        const Lock lock(mutex_);
        const CommonSettings before = book_.data().common;
        const SettingsResult result = book_.set(setting, value);
        if (result != SettingsResult::kOk) {
            return error_of(result);
        }
        changed = !(book_.data().common == before);
    }
    if (changed) {
        wake_writer(setting == Setting::kMicGainDb ? kChanged | kMicGain : kChanged);
        wake_engine();
    }
    return ESP_OK;
}

esp_err_t SettingsStore::write_profile(size_t index, const ProfileUpdate &update) {
    SettingsResult result;
    {
        const Lock lock(mutex_);
        result = book_.write_profile(index, update, state_);
    }
    if (result == SettingsResult::kOk) {
        wake_writer(kChanged);
    }
    return error_of(result);
}

esp_err_t SettingsStore::select_profile(size_t index) {
    SettingsResult result;
    {
        const Lock lock(mutex_);
        result = book_.select_profile(index, state_);
    }
    if (result == SettingsResult::kOk) {
        wake_writer(kChanged);
    }
    return error_of(result);
}

esp_err_t SettingsStore::set_cw(uint8_t speed_wpm, uint16_t pitch_hz) {
    if (speed_wpm < kMinRadioWpm || speed_wpm > kMaxRadioWpm || pitch_hz < kMinPitchHz || pitch_hz > kMaxPitchHz) {
        return ESP_ERR_INVALID_ARG;
    }
    const uint32_t cw =
        packed({.speed_wpm = std::clamp(speed_wpm, kMinKeyerWpm, kMaxKeyerWpm), .pitch_hz = pitch_hz});
    if (cw_.exchange(cw) != cw) {
        wake_engine();
    }
    return ESP_OK;
}

void SettingsStore::connect_requested() {
    const Lock lock(mutex_);
    book_.connect_requested();
}

void SettingsStore::connect_done() {
    const Lock lock(mutex_);
    book_.connect_done();
}

void SettingsStore::client_state(ClientState state) {
    const Lock lock(mutex_);
    state_ = state;
}

void SettingsStore::keying(bool on) {
    keying_.store(on);
    wake_writer(kActivity);
}

void SettingsStore::transmitting(bool on) {
    transmitting_.store(on);
    wake_writer(kActivity);
}

void SettingsStore::wake_writer(uint32_t bits) {
    const TaskHandle_t writer = writer_.load();
    if (writer != nullptr) {
        xTaskNotify(writer, bits, eSetBits);
    }
}

void SettingsStore::wake_engine() {
    const TaskHandle_t engine = engine_.load();
    if (engine != nullptr) {
        notify_engine(engine, engine_event::kSettings);
    }
}

void SettingsStore::task_entry(void *store) {
    static_cast<SettingsStore *>(store)->run();
}

void SettingsStore::run() {
    WriteDelay delay;
    while (true) {
        const std::optional<uint32_t> wait = delay.wait_ms(now_ms());
        if (wait == 0u) {
            write(delay);
            continue;
        }
        uint32_t bits = 0;
        (void)xTaskNotifyWait(0, UINT32_MAX, &bits, wait ? pdMS_TO_TICKS(*wait) : portMAX_DELAY);
        if ((bits & kActivity) != 0) {
            delay.activity(busy(), now_ms());
        }
        if ((bits & kChanged) != 0) {
            delay.changed(now_ms());
        }
        if ((bits & kMicGain) != 0) {
            const esp_err_t ret = codec_->set_mic_gain(common().mic_gain_db);
            if (ret != ESP_OK) {
                ESP_LOGW(TAG, "Microphone gain not set: %s", esp_err_to_name(ret));
            }
        }
    }
}

// Blob by blob, with the lock free while the flash is written
void SettingsStore::write(WriteDelay &delay) {
    delay.writing();
    if (nvs_ == 0) {
        return;
    }
    for (size_t blob = 0; blob < SettingsBook::kBlobs; ++blob) {
        std::array<uint8_t, kBlobMax> bytes;
        size_t length = 0;
        {
            const Lock lock(mutex_);
            if (!book_.unwritten(blob, bytes, length)) {
                continue;
            }
        }
        // Keying that started meanwhile: the rest waits
        if (busy()) {
            delay.changed(now_ms());
            delay.activity(true, now_ms());
            return;
        }
        esp_err_t ret = nvs_set_blob(nvs_, kKeys[blob], bytes.data(), length);
        if (ret == ESP_OK) {
            ret = nvs_commit(nvs_);
        }
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "%s not written: %s", kKeys[blob], esp_err_to_name(ret));
            continue;
        }
        const Lock lock(mutex_);
        book_.written(blob, std::span(bytes).first(length));
    }
}

}  // namespace rrc
