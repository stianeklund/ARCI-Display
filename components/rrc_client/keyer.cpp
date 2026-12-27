#include "keyer.h"

#include <algorithm>
#include <new>

extern "C" {
#include "keyer/cw_keyer.h"
}

namespace rrc {
namespace {

constexpr uint8_t kWeight = 30;       // Dash three times the dot
constexpr uint16_t kKeyDelayMs = 50;  // OpenRRC's default. Only travels in the key events

KeyerOutput &output_of(void *context) {
    return *static_cast<KeyerOutput *>(context);
}

void send_key_event(void *context, const cwk_event *event) {
    output_of(context).key_event((event->key & 1u) != 0, event->tick);
}

void sidetone_start(void *context, uint16_t hz, uint8_t db, uint16_t duration_ms) {
    output_of(context).tone_start(hz, db, duration_ms);
}

void sidetone_release(void *context, uint16_t release_ms) {
    output_of(context).tone_release(release_ms);
}

}  // namespace

struct Keyer::State {
    cw_keyer keyer;
};

Keyer::Keyer() = default;
Keyer::~Keyer() = default;

bool Keyer::init(const KeyerSettings &settings, KeyerOutput &output) {
    state_.reset(new (std::nothrow) State);
    if (!state_) {
        return false;
    }

    cw_keyer_config config = {};
    config.control_panel = true;
    config.enable = true;
    config.speed_wpm = settings.speed_wpm;
    config.iambic = CWK_IAMBIC_MODE_B;
    config.paddle_reverse = settings.paddle_reverse;
    config.weight = kWeight;
    config.sidetone_hz = settings.sidetone_hz;
    config.sidetone_db = settings.sidetone_db;
    config.sidetone_key_input = true;
    config.sidetone_paddle = true;
    config.key_delay_ms = kKeyDelayMs;
    config.in0_mode = CWK_IN0_STRAIGHT_KEY;

    // The callbacks left out drive outputs, PTT, the radio and the log. The keyer skips a null one.
    cw_keyer_hal hal = {};
    hal.ctx = &output;
    hal.send_key_event = send_key_event;
    hal.sidetone_start = sidetone_start;
    hal.sidetone_release = sidetone_release;

    cw_keyer_init(&state_->keyer, &config, &hal);
    return true;
}

void Keyer::tick(const Contacts &contacts, uint32_t now_ms) {
    cw_keyer &keyer = state_->keyer;
    keyer.in.paddle_tip_closed = contact(KeyLine::kDot).update(contacts.dot);
    keyer.in.paddle_ring_closed = contact(KeyLine::kDash).update(contacts.dash);
    keyer.in.straight_key_closed = contact(KeyLine::kStraight).update(contacts.straight);
    now_ms_ = now_ms;
    keyer.cp_tick = now_ms - 1;  // The keyer counts up before it uses the value
    cw_keyer_tick_1ms(&keyer);
}

// From cp_idle() in cw_keyer.c: in this state a tick with open contacts counts cp_tick up and does nothing else
bool Keyer::at_rest() const {
    const cw_keyer &keyer = state_->keyer;
    return keyer.cp_state == CWK_CP_IDLE && keyer.cp_count == 0 && keyer.cp_contacts == 0 &&
           !cw_keyer_text_active(&keyer) &&
           std::all_of(contacts_.begin(), contacts_.end(),
                       [](const ContactDebounce &c) { return !c.closed() && c.settled(); });
}

}  // namespace rrc
