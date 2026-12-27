// Contacts are closed by switching a pin's pull-up to a pull-down and back, so the real pin, interrupt and
// engine are used. The pins stay inputs.
#include <algorithm>
#include <cinttypes>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "key_inputs.h"
#include "keying_self_test.h"
#include "sdkconfig.h"

namespace rrc {
namespace {

constexpr const char *TAG = "KEYING";

constexpr uint32_t kDitMs = 1200 / CONFIG_RRC_KEYER_SPEED_WPM;
constexpr uint32_t kPauseMs = 500;  // Longer than any tail, so each press starts from rest
constexpr uint32_t kBouncePauseMs = 450;
constexpr uint32_t kShortPressUs = 300;
// Bounce: intervals that vary, over before the debounce time of 5 ms
constexpr uint32_t kBounceMinUs = 20;
constexpr uint32_t kBounceMaxUs = 900;
constexpr uint32_t kBounceTotalUs = 3'800;
constexpr uint32_t kBounceLimitUs = 4'000;
constexpr uint32_t kSpikeLimitUs = 5;
constexpr uint32_t kSpikePauseMs = 50;
constexpr uint32_t kRestMs = 10'000;
constexpr uint32_t kStartDelayMs = 5'000;

constexpr uint32_t kStackBytes = 4096;
constexpr UBaseType_t kPriority = 2;
constexpr BaseType_t kCore = 0;

constexpr gpio_num_t kKeyingPins[] = {kDotPin, kDashPin, kStraightKeyPin};

void set_contact(gpio_num_t pin, bool closed) {
    ESP_ERROR_CHECK_WITHOUT_ABORT(gpio_set_pull_mode(pin, closed ? GPIO_PULLDOWN_ONLY : GPIO_PULLUP_ONLY));
}

void wait_ms(uint32_t ms) {
    vTaskDelay(pdMS_TO_TICKS(ms));
}

// The same intervals on every run (xorshift)
class Bounce {
public:
    // Closes or opens with bounces
    void to(gpio_num_t pin, bool closed) {
        const int64_t start_us = esp_timer_get_time();
        bool level = closed;
        uint32_t total_us = 0;
        while (true) {
            const uint32_t us = kBounceMinUs + next() % (kBounceMaxUs - kBounceMinUs + 1);
            if (total_us + us > kBounceTotalUs) {
                break;
            }
            set_contact(pin, level);
            esp_rom_delay_us(us);
            total_us += us;
            level = !level;
        }
        set_contact(pin, closed);
        longest_us_ = std::max(longest_us_, esp_timer_get_time() - start_us);
    }

    int64_t longest_us() const { return longest_us_; }

private:
    uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }

    uint32_t state_ = 0x2545f491;
    int64_t longest_us_ = 0;
};

// One part of the test: elements and engine wake-ups since it started, and pins that read wrong
class Part {
public:
    Part(const Engine &engine, const char *name)
        : engine_(engine), name_(name), elements_(engine.elements()), wakes_(engine.wakes()),
          since_us_(esp_timer_get_time()) {}

    // The pin must read as the simulated contact is. Only the first wrong one is logged
    void check(gpio_num_t pin, bool closed) {
        const int level = gpio_get_level(pin);
        if (level != (closed ? 0 : 1) && wrong_++ == 0) {
            ESP_LOGW(TAG, "self test, %s: GPIO%d reads %d with the contact %s", name_, pin, level,
                     closed ? "closed" : "open");
        }
    }

    uint32_t wakes() const { return engine_.wakes() - wakes_; }

    void log_wakes(const char *when) const {
        const auto ms = static_cast<uint32_t>((esp_timer_get_time() - since_us_) / 1000);
        ESP_LOGI(TAG, "self test, engine wake-ups %s: %" PRIu32 " in %" PRIu32 " ms, %" PRIu32 " per second", when,
                 wakes(), ms, ms == 0 ? 0 : static_cast<uint32_t>(uint64_t{wakes()} * 1000 / ms));
    }

    // Call with all contacts open and the last element over
    void done(uint32_t expected) {
        for (const gpio_num_t pin : kKeyingPins) {
            check(pin, false);
        }
        const uint32_t counted = engine_.elements() - elements_;
        ESP_LOGI(TAG, "self test, %s: elements expected %" PRIu32 ", counted %" PRIu32 ", wrong pin levels %" PRIu32 "%s",
                 name_, expected, counted, wrong_, counted == expected && wrong_ == 0 ? "" : "  <-- DIFFERS");
    }

private:
    const Engine &engine_;
    const char *name_;
    uint32_t elements_;
    uint32_t wakes_;
    int64_t since_us_;
    uint32_t wrong_ = 0;
};

void press(Part &part, gpio_num_t pin, uint32_t ms) {
    set_contact(pin, true);
    wait_ms(ms);
    part.check(pin, true);
    set_contact(pin, false);
}

void single_dots(const Engine &engine) {
    constexpr uint32_t kCount = 20;
    Part part(engine, "single dots");
    for (uint32_t i = 0; i < kCount; ++i) {
        press(part, kDotPin, kDitMs / 2);
        wait_ms(kPauseMs);
    }
    part.done(kCount);
}

// Released in the middle of the last element
void held_paddle(const Engine &engine, const char *name, gpio_num_t pin, uint32_t elements, uint32_t period_ms,
                 uint32_t into_last_ms) {
    Part part(engine, name);
    set_contact(pin, true);
    wait_ms((elements - 1) * period_ms + into_last_ms);
    part.log_wakes("while keying");
    part.check(pin, true);
    set_contact(pin, false);
    wait_ms(kPauseMs);
    part.done(elements);
}

// Dot first, then dash as well. Both released in the second dash: iambic B then adds a dot
void squeezes(const Engine &engine) {
    constexpr uint32_t kCount = 10;
    constexpr uint32_t kElements = 5;  // . - . - .
    Part part(engine, "squeezes");
    for (uint32_t i = 0; i < kCount; ++i) {
        set_contact(kDotPin, true);
        wait_ms(kDitMs / 3);
        set_contact(kDashPin, true);
        wait_ms(kDitMs * 19 / 2 - kDitMs / 3);
        part.check(kDotPin, true);
        part.check(kDashPin, true);
        set_contact(kDotPin, false);
        set_contact(kDashPin, false);
        wait_ms(kDitMs * 4 + kPauseMs);  // The dot that follows, then the pause
    }
    part.done(kCount * kElements);
}

void straight_key(const Engine &engine) {
    constexpr uint32_t kLengthsMs[] = {20, 60, 250, 900};  // One element each: under the keyer's limit of 1 s
    Part part(engine, "straight key");
    for (const uint32_t ms : kLengthsMs) {
        press(part, kStraightKeyPin, ms);
        wait_ms(kPauseMs);
    }
    part.done(std::size(kLengthsMs));
}

void short_presses(const Engine &engine) {
    constexpr uint32_t kCount = 10;
    Part part(engine, "short presses");
    int64_t longest_us = 0;
    for (uint32_t i = 0; i < kCount; ++i) {
        const int64_t start_us = esp_timer_get_time();
        set_contact(kDotPin, true);
        esp_rom_delay_us(kShortPressUs);
        part.check(kDotPin, true);
        set_contact(kDotPin, false);
        longest_us = std::max(longest_us, esp_timer_get_time() - start_us);
        wait_ms(kPauseMs);
    }
    ESP_LOGI(TAG, "self test, short presses: the longest was %" PRId64 " us", longest_us);
    part.done(kCount);
}

void bouncing_presses(const Engine &engine, const char *name, gpio_num_t pin, uint32_t count, Bounce &bounce) {
    Part part(engine, name);
    for (uint32_t i = 0; i < count; ++i) {
        bounce.to(pin, true);
        wait_ms(kDitMs / 2);
        part.check(pin, true);
        bounce.to(pin, false);
        wait_ms(kBouncePauseMs);
    }
    part.done(count);
}

// Pulses of a few us on an open contact, as noise would make. Interrupts are held off so that nothing stretches them.
// Whether the pin follows so short a pull depends on what hangs on it: the wake-ups tell how many reached it.
void spikes(const Engine &engine) {
    constexpr uint32_t kCount = 20;
    static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    Part part(engine, "spikes");
    uint32_t seen = 0;
    int64_t longest_us = 0;
    for (uint32_t i = 0; i < kCount; ++i) {
        const uint32_t wakes = part.wakes();
        portENTER_CRITICAL(&mux);
        const int64_t start_us = esp_timer_get_time();
        set_contact(kDotPin, true);
        set_contact(kDotPin, false);
        const int64_t us = esp_timer_get_time() - start_us;
        portEXIT_CRITICAL(&mux);
        longest_us = std::max(longest_us, us);
        wait_ms(kSpikePauseMs);
        seen += part.wakes() != wakes ? 1 : 0;
    }
    ESP_LOGI(TAG,
             "self test, spikes: %" PRIu32 " of %" PRIu32 " woke the engine, the longest was %" PRId64 " us%s", seen,
             kCount, longest_us, longest_us < kSpikeLimitUs ? "" : " (too long for a spike)");
    part.done(0);
}

void rest(const Engine &engine) {
    Part part(engine, "rest");
    wait_ms(kRestMs);
    part.log_wakes("at rest");
    part.done(0);
}

void self_test_task(void *context) {
    const Engine &engine = *static_cast<const Engine *>(context);
    wait_ms(kStartDelayMs);
    while (true) {
        ESP_LOGI(TAG, "self test starts: do not key meanwhile");
        Bounce bounce;
        single_dots(engine);
        held_paddle(engine, "held dot", kDotPin, 25, 2 * kDitMs, kDitMs / 2);
        held_paddle(engine, "held dash", kDashPin, 13, 4 * kDitMs, 3 * kDitMs / 2);
        squeezes(engine);
        straight_key(engine);
        short_presses(engine);
        bouncing_presses(engine, "bouncing dot presses", kDotPin, 30, bounce);
        bouncing_presses(engine, "bouncing dash presses", kDashPin, 10, bounce);
        bouncing_presses(engine, "bouncing straight key presses", kStraightKeyPin, 10, bounce);
        ESP_LOGI(TAG, "self test, bounce: the longest was %" PRId64 " us%s", bounce.longest_us(),
                 bounce.longest_us() < kBounceLimitUs ? "" : " (stretched: an extra element may be right)");
        spikes(engine);
        rest(engine);
    }
}

}  // namespace

void keying_self_test_start(const Engine &engine) {
    static StaticTask_t task_memory;
    static StackType_t stack[kStackBytes];
    xTaskCreateStaticPinnedToCore(self_test_task, "rrc_self_test", kStackBytes, const_cast<Engine *>(&engine),
                                  kPriority, stack, &task_memory, kCore);
}

}  // namespace rrc
