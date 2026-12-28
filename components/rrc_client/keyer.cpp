#include "keyer.h"

#include <algorithm>
#include <new>

extern "C" {
#include "keyer/cw_keyer.h"
}

namespace rrc {
namespace {

constexpr uint8_t kWeight = 30;       // Dash three times the dot

static_assert(KeyEventWire{}.size() == CWK_EVENT_WIRE_LEN);

KeyerOutput &output_of(void *context) {
    return *static_cast<KeyerOutput *>(context);
}

void send_key_event(void *context, const cwk_event *event) {
    KeyEventWire wire;
    cwk_event_encode(event, wire.data());
    output_of(context).key_event((event->key & 1u) != 0, event->tick, wire);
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
    config.key_delay_ms = settings.key_delay_ms;
    config.in0_mode = CWK_IN0_STRAIGHT_KEY;

    // The callbacks left out drive outputs, PTT, the radio and the log. The keyer skips a null one.
    cw_keyer_hal hal = {};
    hal.ctx = &output;
    hal.send_key_event = send_key_event;
    hal.sidetone_start = sidetone_start;
    hal.sidetone_release = sidetone_release;

    cw_keyer_init(&state_->keyer, &config, &hal);
    output_ = &output;
    straight_key_ = settings.straight_key;
    return true;
}

bool Keyer::configure(const KeyerSettings &settings) {
    waiting_ = settings;
    waits_ = true;
    const bool jack_changed = settings.straight_key != straight_key_;
    if (jack_changed) {
        release();
        contacts_ = {};  // None counts before it is seen open, whatever it meant until now
        straight_key_ = settings.straight_key;
    }
    apply_waiting();
    return jack_changed;
}

// Between two elements. OpenRRC itself takes the key delay over in idle without contacts, so it is only set here when
// the keyer is at rest: the next contact then starts an element at once, with whatever delay it finds
void Keyer::apply_waiting() {
    cw_keyer &keyer = state_->keyer;
    if (!waits_ || keyer.cp_state != CWK_CP_IDLE) {
        return;
    }
    waits_ = false;
    keyer.cfg.speed_wpm = waiting_.speed_wpm;
    keyer.cfg.sidetone_hz = waiting_.sidetone_hz;
    keyer.cfg.sidetone_db = waiting_.sidetone_db;
    keyer.cfg.paddle_reverse = waiting_.paddle_reverse;
    keyer.cfg.key_delay_ms = waiting_.key_delay_ms;
    if (at_rest()) {
        keyer.cp_key_param = waiting_.key_delay_ms;
    }
}

bool Keyer::rx_hold() const {
    return cw_keyer_rx_hold(&state_->keyer);
}

// cw_keyer_abort() does nothing on a control panel, so the keyer starts over and the end of the element is sent here
void Keyer::release() {
    cw_keyer &keyer = state_->keyer;
    const bool down = keyer.cp_key;
    const bool tone = keyer.cp_sidetone_on;
    const cwk_event up = {
        .tick = now_ms_,
        .key = 0,
        .delay_ms = keyer.cp_key_param,
        .dit_ms = keyer.cp_dit_ms,
        .seq = static_cast<uint8_t>(keyer.cp_seq + 1),
    };
    const cw_keyer_config config = keyer.cfg;
    const cw_keyer_hal hal = keyer.hal;
    cw_keyer_init(&keyer, &config, &hal);
    keyer.cp_seq = up.seq;
    // The keyer would take it over at its next idle tick: at rest there may be none before the next element
    keyer.cp_key_param = static_cast<uint8_t>(config.key_delay_ms);
    for (ContactDebounce &contact : contacts_) {
        contact.require_open();
    }
    if (tone) {
        output_->tone_release(0);
    }
    if (down) {
        send_key_event(output_, &up);
    }
}

void Keyer::tick(const Contacts &contacts, uint32_t now_ms) {
    apply_waiting();  // Before the contacts: a keyer that was at rest still is
    cw_keyer &keyer = state_->keyer;
    const bool dot = contact(KeyLine::kDot).update(contacts.dot);
    // An unused DASH is left as it is: at rest, and not seen open
    const bool dash = used(KeyLine::kDash) && contact(KeyLine::kDash).update(contacts.dash);
    const bool straight = contact(KeyLine::kStraight).update(contacts.straight);
    keyer.in.paddle_tip_closed = dot && !straight_key_;
    keyer.in.paddle_ring_closed = dash;
    keyer.in.straight_key_closed = straight || (dot && straight_key_);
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
