// The sound tap of the client, through View into pictures in PSRAM, and from those by PPA into the panel's one frame
// buffer. All in the LVGL task, which also owns the FFT.
#include "sound_scope.h"

#include <array>
#include <atomic>
#include <new>
#include <optional>

#include "dl_fft_base.h"
#include "dl_rfft.h"
#include "driver/ppa.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rrc_client.h"
#include "scope_log.h"
#include "scope_view.h"

namespace sound_scope {
namespace {

constexpr const char *TAG = "SOUND_SCOPE";

// The panel as it is built: portrait, shown turned by 270 degrees
constexpr int kPanelWidth = 720;
constexpr int kPanelHeight = 1280;
constexpr size_t kFrameBytes = size_t{kPanelWidth} * kPanelHeight * sizeof(uint16_t);

constexpr size_t kCacheLine = 128;       // Enough for either size of the L2 line
constexpr int64_t kPauseUs = 50'000;     // Longer than the copies of a tick take
constexpr size_t kReadSamples = 512;

struct State {
    View view;
    std::array<int16_t, kReadSamples> sound{};
};

// The copies of a pane under way, counted down in the interrupt: in internal RAM
struct Copies {
    log::Part done;  // What the log calls the time they took
    std::atomic<uint32_t> under_way{0};
    int64_t started_us = 0;
};
std::array<Copies, kPanes> copies = {{{log::Part::kCurveDone}, {log::Part::kWaterfallDone}}};

bool copying(Pane pane) {
    return copies[static_cast<size_t>(pane)].under_way.load(std::memory_order_acquire) != 0;
}

bool copy_done(ppa_client_handle_t, ppa_event_data_t *, void *context) {
    Copies &of = *static_cast<Copies *>(context);
    if (of.under_way.fetch_sub(1, std::memory_order_acq_rel) == 1) {
        log::took(of.done, esp_timer_get_time() - of.started_us);
    }
    return false;
}

// The tables of both sizes, which the transform takes one of
struct Ffts {
    dl_fft_s16_t *usual = nullptr;
    dl_fft_s16_t *fine = nullptr;
};

int transform(void *context, int16_t *data, size_t points, int exponent) {
    const Ffts &ffts = *static_cast<const Ffts *>(context);
    int result = 0;
    dl_rfft_s16_hp_run(points == kFftPoints ? ffts.usual : ffts.fine, data, exponent, &result);
    return result;
}

class Scope {
public:
    void start(esp_lcd_panel_handle_t panel) {
        panel_ = panel;
        log::start();
    }

    bool open(const Place &place) {
        wait_for_copies();
        open_ = on_screen(place.area) && allocate() && state_->view.open(place);
        return open_;
    }

    void tick(const Look &look) {
        if (!open_) {
            return;
        }
        // Only the curve's own copy: the waterfall's takes longer than a tick, and the curve goes on beside it
        if (copying(Pane::kCurve)) {
            log::skipped();  // The sound waits in the tap
            return;
        }
        const rrc::SoundSource wanted =
            look.source == Source::Sent ? rrc::SoundSource::kSent : rrc::SoundSource::kRadio;
        if (source_ != wanted && rrc_client_sound_open(wanted) == ESP_OK) {
            source_ = wanted;
        }

        const int64_t start = esp_timer_get_time();
        dl_fft_cfg_round(6);  // The rounding of this task's vector unit, as dl_fft sets it at init
        View &view = state_->view;
        view.begin(look);
        for (size_t taken = 0; taken + kReadSamples <= View::kMaxSamplesPerTick;) {
            const size_t count = rrc_client_sound_read(state_->sound.data(), kReadSamples);
            if (count == 0) {
                break;
            }
            view.feed({state_->sound.data(), count});
            taken += count;
        }
        const int64_t fed = esp_timer_get_time();
        const bool waterfall_copying = copying(Pane::kWaterfall);  // From here on it can only end
        view.finish(waterfall_copying);
        const int64_t drawn = esp_timer_get_time();
        log::took(log::Part::kSound, fed - start);
        log::took(log::Part::kDraw, drawn - fed);

        // The curve first: its copy is short, and the next tick waits for it
        bool started = copy(Pane::kCurve);
        if (!waterfall_copying) {
            started |= copy(Pane::kWaterfall);
        } else if (view.rows_waiting()) {
            log::waterfall_skipped();
        }
        if (started) {
            log::took(log::Part::kCopyCall, esp_timer_get_time() - drawn);
        }
    }

    void pause() {
        wait_for_copies();
        if (ready_) {
            state_->view.show_anew();  // LVGL draws over it
        }
        if (source_) {
            rrc_client_sound_rest();  // Nothing takes the sound until the next tick
        }
    }

    void close() {
        wait_for_copies();
        if (source_) {
            rrc_client_sound_close();
            source_.reset();
        }
        open_ = false;
    }

private:
    static bool on_screen(const Area &area) {
        return area.left >= 0 && area.top >= 0 && area.left + area.width <= kPanelHeight &&
               area.top + area.height <= kPanelWidth;
    }

    static void wait_for_copies() {
        const int64_t until = esp_timer_get_time() + kPauseUs;
        while ((copying(Pane::kCurve) || copying(Pane::kWaterfall)) && esp_timer_get_time() < until) {
            vTaskDelay(1);
        }
    }

    // What a failed call got is kept for the next
    bool allocate() {
        if (ready_) {
            return true;
        }
        if (panel_ == nullptr) {
            return false;
        }
        void *frame_buffer = nullptr;
        if (esp_lcd_dpi_panel_get_frame_buffer(panel_, 1, &frame_buffer) != ESP_OK) {
            return false;
        }
        frame_buffer_ = static_cast<uint16_t *>(frame_buffer);

        // Not cleared: one large write to PSRAM disturbs the audio, and View shows only what it has written
        const auto picture = [](uint16_t *&pixels, size_t count) {
            if (pixels == nullptr) {
                pixels = static_cast<uint16_t *>(heap_caps_aligned_alloc(kCacheLine, count * sizeof(uint16_t),
                                                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA));
            }
            return pixels != nullptr;
        };
        if (state_ == nullptr) {
            void *memory = heap_caps_aligned_alloc(alignof(State), sizeof(State), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            state_ = memory != nullptr ? new (memory) State : nullptr;
        }
        if (memory_.fft == nullptr) {  // The vector instructions take 16-byte aligned data in internal RAM
            memory_.fft = static_cast<int16_t *>(
                heap_caps_aligned_alloc(16, kFinePoints * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        }
        if (ffts_.usual == nullptr) {
            ffts_.usual = dl_rfft_s16_init(kFftPoints, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        }
        if (ffts_.fine == nullptr) {
            ffts_.fine = dl_rfft_s16_init(kFinePoints, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        }
        if (!picture(memory_.background, View::kBackgroundPixels) || !picture(memory_.curve, View::kCurvePixels) ||
            !picture(memory_.ring, View::kRingPixels) || state_ == nullptr || memory_.fft == nullptr ||
            ffts_.usual == nullptr || ffts_.fine == nullptr || !register_ppa()) {
            ESP_LOGE(TAG, "No memory for the pictures");
            return false;
        }
        state_->view.init(memory_, transform, &ffts_);
        ready_ = true;
        return true;
    }

    bool register_ppa() {
        if (ppa_ != nullptr) {
            return true;
        }
        ppa_client_config_t config = {};
        config.oper_type = PPA_OPERATION_SRM;
        // Twice the copies of both panes: a driver may call back before it has taken the finished one back
        config.max_pending_trans_num = 2 * kPanes * View::kMaxPaneBlits;
        if (ppa_register_client(&config, &ppa_) != ESP_OK) {
            return false;
        }
        const ppa_event_callbacks_t callbacks = {.on_trans_done = copy_done};
        return ppa_client_register_event_callbacks(ppa_, &callbacks) == ESP_OK;
    }

    // What of the pane the screen does not show yet. False when there is nothing
    bool copy(Pane pane) {
        std::array<Blit, View::kMaxPaneBlits> blits;
        const size_t count = state_->view.take(pane, blits);
        if (count == 0) {
            return false;
        }
        Copies &of = copies[static_cast<size_t>(pane)];
        of.started_us = esp_timer_get_time();
        of.under_way.store(count, std::memory_order_release);
        for (size_t i = 0; i < count; ++i) {
            if (start_copy(blits[i], of) != ESP_OK) {
                of.under_way.fetch_sub(1, std::memory_order_acq_rel);
                state_->view.show_anew();  // Again at the next tick
            }
        }
        return true;
    }

    // Turned on the way, as lv_display_rotate_area() has it for 270 degrees
    esp_err_t start_copy(const Blit &blit, Copies &of) {
        // The time a copy takes goes by its pixels, whatever their size. Two of 16 bits, one above the other, lie side
        // by side in the panel's buffer: a pair of them is copied there as one pixel of 32 bits, which stays as it is
        const int rows = blit.paired ? 2 : 1;  // In a row of pixels
        const ppa_srm_color_mode_t color = blit.paired ? PPA_SRM_COLOR_MODE_ARGB8888 : PPA_SRM_COLOR_MODE_RGB565;
        ppa_srm_oper_config_t config = {};
        config.in.buffer = blit.picture;
        config.in.pic_w = blit.stride;
        config.in.pic_h = blit.rows / rows;
        config.in.block_w = blit.width;
        config.in.block_h = blit.height / rows;
        config.in.block_offset_x = blit.x;
        config.in.block_offset_y = blit.y / rows;
        config.in.srm_cm = color;
        config.out.buffer = frame_buffer_;
        config.out.buffer_size = kFrameBytes;
        config.out.pic_w = kPanelWidth / rows;
        config.out.pic_h = kPanelHeight;
        config.out.block_offset_x = (kPanelWidth - blit.to_y - blit.height) / rows;
        config.out.block_offset_y = blit.to_x;
        config.out.srm_cm = color;
        config.rotation_angle = PPA_SRM_ROTATION_ANGLE_270;  // Counter-clockwise
        config.scale_x = 1.0f;
        config.scale_y = 1.0f;
        config.mode = PPA_TRANS_MODE_NON_BLOCKING;
        config.user_data = &of;
        return ppa_do_scale_rotate_mirror(ppa_, &config);
    }

    esp_lcd_panel_handle_t panel_ = nullptr;
    uint16_t *frame_buffer_ = nullptr;
    View::Memory memory_{};
    State *state_ = nullptr;  // PSRAM
    Ffts ffts_{};
    ppa_client_handle_t ppa_ = nullptr;
    std::optional<rrc::SoundSource> source_;  // Of the tap, while it is open
    bool ready_ = false;
    bool open_ = false;
};

Scope scope;

}  // namespace

void start(esp_lcd_panel_handle_t panel) {
    scope.start(panel);
}

bool open(const Place &place) {
    return scope.open(place);
}

void tick(const Look &look) {
    scope.tick(look);
}

void pause() {
    scope.pause();
}

void close() {
    scope.close();
}

}  // namespace sound_scope
