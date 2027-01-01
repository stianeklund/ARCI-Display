#include "radio_model.h"

#include <tuple>

#include "cat_parser.h"
#include "cat_polling.h"
#include "esp_log.h"
#include "radio/radio_subjects.h"
#include "remote/remote_client.h"
#include "remote_built.h"
#include "uart.h"

namespace {
bool updates_off() { return lv_subject_get_int(&radio_updates_from_arci_subject) == 0; }  // Below 0: not known

// ARCI tells the start of a transmission by itself
bool automatic_updates() {
    const cat_ai_mode_t mode = cat_polling_get_ai_mode();
    return mode == AI_MODE_ON || mode == AI_MODE_ON_BACKUP;
}

constexpr char kTag[] = "RADIO_MODEL";
constexpr uint32_t kConsoleTickMs = 40;
constexpr uint32_t kSecondMs = 1000;
// ARCI does not repeat an equal IF, so in a long transmission nothing confirms that it still goes on.
// More than one question must fit in TxTracker::kTimeLimitMs, because an answer can be lost
constexpr uint32_t kAskStateMs = 10'000;
static_assert(3 * kAskStateMs < radio::TxTracker::kTimeLimitMs);
// ARCI answers with the last values it got. Just after the start these are still the ones of receive
constexpr uint32_t kAskMetersAfterMs = 500;

void ask(const char *command) {
    if (const esp_err_t error = uart_write_message(command); error != ESP_OK) {
        ESP_LOGW(kTag, "%s not sent: %s", command, esp_err_to_name(error));
    }
}

bool equal(const radio::MeterBallistics::Fractions &a, const radio::MeterBallistics::Fractions &b) {
    const auto all = [](const radio::MeterBallistics::Fractions &f) {
        return std::tie(f.signal, f.signal_peak, f.power, f.power_peak, f.alc, f.compression, f.swr, f.high_swr);
    };
    return all(a) == all(b);
}

bool equal(const radio::VfoView::Shown &a, const radio::VfoView::Shown &b) {
    const auto all = [](const radio::VfoView::Shown &s) {
        return std::tie(s.main_hz, s.second_hz, s.main_vfo, s.second_vfo, s.split, s.split_known, s.memory_channel,
                        s.memory_name_known, s.memory_name);
    };
    return all(a) == all(b);
}
}  // namespace

RadioModel &radio_model() {
    static RadioModel model;
    return model;
}

template <auto Method>
lv_timer_t *RadioModel::every(uint32_t period_ms) {
    return lv_timer_create(
        [](lv_timer_t *timer) { (static_cast<RadioModel *>(lv_timer_get_user_data(timer))->*Method)(); }, period_ms,
        this);
}

template <auto Method>
bool RadioModel::follow(lv_subject_t &subject) {
    return lv_subject_add_observer(
               &subject,
               [](lv_observer_t *observer, lv_subject_t *) {
                   (static_cast<RadioModel *>(lv_observer_get_user_data(observer))->*Method)();
               },
               this) != nullptr;
}

esp_err_t RadioModel::start() {
    if (meter_timer_) return ESP_OK;
    link_ = radio::LinkMonitor(lv_tick_get());
    for (lv_subject_t &part : parts_) lv_subject_init_pointer(&part, this);
    return create_timers() && observe_radio() ? ESP_OK : ESP_ERR_NO_MEM;
}

bool RadioModel::create_timers() {
    meter_timer_ = every<&RadioModel::on_meter_tick>(radio::MeterBallistics::kTickMs);
    return meter_timer_ && every<&RadioModel::on_console_tick>(kConsoleTickMs) &&
           every<&RadioModel::on_second>(kSecondMs);
}

bool RadioModel::observe_radio() {
    return follow<&RadioModel::on_event>(radio_event_subject) &&
           follow<&RadioModel::on_vfo_state>(radio_vfo_consolidated_subject) &&
           follow<&RadioModel::on_memory_answer>(radio_memory_channel_subject) &&
           follow<&RadioModel::on_mode>(radio_mode_subject) &&
           follow<&RadioModel::on_if_mode>(radio_if_data_subject) &&
           follow<&RadioModel::on_data_mode>(radio_data_mode_subject) &&
           follow<&RadioModel::on_transverter>(radio_transverter_state_subject) &&
           follow<&RadioModel::on_transverter>(radio_transverter_enabled_subject) &&
           follow<&RadioModel::on_notch>(radio_notch_subject) &&
           follow<&RadioModel::on_af_gain>(radio_af_gain_subject) &&
           follow<&RadioModel::on_rf_gain>(radio_rf_gain_subject) &&
           follow<&RadioModel::on_options>(radio_smeter_averaging_subject) &&
           follow<&RadioModel::on_options>(radio_peak_hold_enabled_subject) &&
           follow<&RadioModel::on_options>(radio_peak_hold_duration_subject) &&
           follow<&RadioModel::on_options>(radio_pep_enabled_subject) &&
           follow<&RadioModel::on_updates>(radio_updates_from_arci_subject);
}

void RadioModel::observe(Part part, lv_observer_cb_t callback, lv_obj_t *owner) {
    lv_subject_add_observer_obj(&parts_[static_cast<size_t>(part)], callback, owner, nullptr);
}

void RadioModel::notify(Part part) { lv_subject_notify(&parts_[static_cast<size_t>(part)]); }

// ---- Messages of the radio

void RadioModel::on_event() {
    using Kind = radio::RadioEvent::Kind;
    const auto &event = *static_cast<const radio::RadioEvent *>(lv_subject_get_pointer(&radio_event_subject));
    const uint32_t now = lv_tick_get();
    if (event.kind == Kind::Tx || event.kind == Kind::TxTune || event.kind == Kind::Rx || event.kind == Kind::If) {
        transmit_watch_.heard(now);
    }
    switch (event.kind) {
        case Kind::None: break;
        case Kind::Tx: transmit_changed(tx_.on_tx(radio::Keying::Normal, now)); break;
        case Kind::TxTune: transmit_changed(tx_.on_tx(radio::Keying::TuneCarrier, now)); break;
        case Kind::Rx: transmit_changed(tx_.on_rx()); break;
        case Kind::If: transmit_changed(tx_.on_if(event.value != 0, now)); break;
        case Kind::Tuner: transmit_changed(tx_.on_tuner(event.value != 0, now)); break;
        case Kind::MainMeter:
            sample(tx_.transmitting() ? radio::Reading::Power : radio::Reading::Signal, event.value);
            break;
        case Kind::Swr: sample(radio::Reading::Swr, event.value); break;
        case Kind::Compression: sample(radio::Reading::Compression, event.value); break;
        case Kind::Alc: sample(radio::Reading::Alc, event.value); break;
    }
    show_transmit_known();
}

void RadioModel::on_vfo_state() {
    vfo_.set_state(*static_cast<const radio::VfoState *>(lv_subject_get_pointer(&radio_vfo_consolidated_subject)));
    show_vfo();
}

void RadioModel::on_memory_answer() {
    const auto &answer = *static_cast<const memory_channel_data_t *>(lv_subject_get_pointer(&radio_memory_channel_subject));
    if (!answer.valid) return;
    vfo_.memory_answer(answer.channel, answer.name);
    show_vfo();
}

void RadioModel::on_mode() {
    cat_mode_ = lv_subject_get_int(&radio_mode_subject);
    ask_for_mode();
}

void RadioModel::on_if_mode() {
    cat_mode_ = static_cast<const kenwood_if_data_t *>(lv_subject_get_pointer(&radio_if_data_subject))->mode;
    ask_for_mode();
}

void RadioModel::on_data_mode() { ask_for_mode(); }

// The offset is added to a frequency when it arrives, so the ones received before are no longer right
void RadioModel::on_transverter() { cat_request_transverter_display_refresh(); }

void RadioModel::on_notch() {
    if (is_manual_notch(lv_subject_get_int(&radio_notch_subject))) ask("BP;");
}

void RadioModel::on_options() {
    meters_.set_options({.smoothing = lv_subject_get_int(&radio_smeter_averaging_subject) != 0,
                         .peak_hold = lv_subject_get_int(&radio_peak_hold_enabled_subject) != 0,
                         .pep = lv_subject_get_int(&radio_pep_enabled_subject) != 0,
                         .peak_interval_ms = static_cast<uint32_t>(lv_subject_get_int(&radio_peak_hold_duration_subject))});
    lv_timer_resume(meter_timer_);
}

void RadioModel::on_updates() {
    if (updates_off()) {
        cat_polling_stop_asking();
        start_questions_.missed();
        transmit_watch_.forget();
    }
    show_transmit_known();
}

// ---- Meters

void RadioModel::sample(radio::Reading reading, int dots) {
    meters_.sample(reading, dots);
    lv_timer_resume(meter_timer_);
    if (reading != radio::Reading::Signal) {
        last_tx_.sample(reading, dots, lv_tick_get());
    } else if (history_.sample(dots, lv_tick_get())) {
        notify(Part::SignalHistory);
    }
}

void RadioModel::on_meter_tick() {
    meters_.tick(lv_tick_get());
    if (meters_.idle()) lv_timer_pause(meter_timer_);
    const auto now_shown = meters_.fractions();
    if (equal(now_shown, shown_meters_)) return;
    shown_meters_ = now_shown;
    notify(Part::Meters);
}

// ---- Transmit

void RadioModel::transmit_changed(bool changed) {
    if (!changed) return;
    const uint32_t now = lv_tick_get();
    if (tx_.transmitting() != transmitting_) {
        transmitting_ = tx_.transmitting();
        transmitting_since_ = state_asked_at_ = lv_tick_get();
        meters_asked_ = false;
        meters_.set_transmit(transmitting_);
        lv_timer_resume(meter_timer_);
        vfo_.set_transmitting(transmitting_);
        show_vfo();
        lv_subject_set_int(&radio_tx_status_subject, transmitting_);
        last_tx_.set_transmit(transmitting_, now);
        if (history_.set_transmit(transmitting_, now)) notify(Part::SignalHistory);
    }
    // After the end: a transmission that ends with the tuner running keeps its rule
    last_tx_.set_tuning(tx_.tuner_active(), now);
    notify(Part::Transmit);
}

bool RadioModel::transmit_known() const {
    if (updates_off()) return false;  // Not even that the radio was switched on
    return link_.state() == radio::LinkMonitor::State::RadioOff || transmit_watch_.known();
}

void RadioModel::show_transmit_known() {
    if (transmit_known() == shown_transmit_known_) return;
    shown_transmit_known_ = transmit_known();
    notify(Part::Transmit);
}

void RadioModel::watch_transmit() {
    const uint32_t now = lv_tick_get();
    if (tx_.tick(now)) {
        transmit_watch_.forget();  // Nobody told the end
        transmit_changed(true);
    }
    const bool automatic = automatic_updates();
    transmit_watch_.tick(now, automatic);
    show_transmit_known();
    const bool answers = link_.state() == radio::LinkMonitor::State::Connected && !updates_off();
    if (answers && transmit_watch_.must_ask(now, automatic)) ask("IF;");
}

// ARCI only passes on what changed. A meter with the value of the last transmission, and a transmission
// that goes on, have to be asked for. The radio answers RM; with SWR, COMP and ALC, but ARCI only with the one
// it received last, so the other two can stay empty until they change
void RadioModel::ask_while_transmitting() {
    if (!transmitting_ || link_.state() == radio::LinkMonitor::State::Lost) return;
    const uint32_t now = lv_tick_get();
    if (!meters_asked_ && now - transmitting_since_ >= kAskMetersAfterMs) {
        meters_asked_ = true;
        ask("RM;");
        ask("SM0;");
    }
    if (now - state_asked_at_ >= kAskStateMs) {
        state_asked_at_ = now;
        ask("IF;");
    }
}

// ---- Frequencies and mode

void RadioModel::show_vfo() {
    if (equal(vfo_.shown(), shown_vfo_)) return;
    shown_vfo_ = vfo_.shown();
    notify(Part::Vfo);
}

void RadioModel::ask_for_mode() {
    const bool data = lv_subject_get_int(&radio_data_mode_subject) > 0;
    for (const char *command : mode_queries_.update(cat_mode_, data)) ask(command);
}

// ---- Link

void RadioModel::on_second() {
    check_link();
    watch_transmit();
}

void RadioModel::check_link() {
    using State = radio::LinkMonitor::State;
    const uint32_t now = lv_tick_get();
    const State before = link_.state();
    if (cat_check_and_reset_activity_flag()) link_.message(now);
    const CatPowerReport report = cat_take_power_report();
    if (report != CatPowerReport::None) link_.power(report == CatPowerReport::On, now);
    link_.tick(now);
    // ARCI answers this one itself: also with the radio off, in transmit, and with its updates switched off.
    // After a restart ARCI has them on again and does not say so
    if (link_.take_question(now, updates_off())) ask("UIDE;");

    const State after = link_.state();
    if (after != before) {
        if (after == State::Lost || after == State::RadioOff) {
            cat_polling_stop_asking();
            transmit_watch_.forget();
            meters_.clear();
            lv_timer_resume(meter_timer_);
            history_.clear();  // Link tells the screens
        }
        notify(Part::Link);
    }
    // Also with the radio off and with the updates of ARCI off: the value is for ARCI itself
    if constexpr (kRemoteBuilt) {
        remote_follow_arci(after == State::Connected || after == State::RadioOff, cat_take_arci_started());
    }

    if (updates_off()) return;
    using Ask = radio::StartQuestions::Ask;
    switch (start_questions_.next(after, report == CatPowerReport::On, now)) {
        case Ask::Nothing: break;
        case Ask::Power: ask("PS;"); break;
        case Ask::All: cat_polling_ask_everything(); break;
    }
}

RadioModel::Answers RadioModel::answers() const {
    using State = radio::LinkMonitor::State;
    if (updates_off()) return Answers::None;
    if (link_.state() == State::RadioOff) return Answers::ArciOnly;
    const bool all_asked = !start_questions_.waits_for_power() && !cat_polling_is_asking();
    return link_.state() == State::Connected && all_asked ? Answers::All : Answers::None;
}

// ---- The value being turned

// ARCI does not say that these are being turned
void RadioModel::on_af_gain() {
    adjust_.af_gain(lv_subject_get_int(&radio_af_gain_subject), lv_tick_get());
    show_turned_value();
}

void RadioModel::on_rf_gain() {
    adjust_.rf_gain(lv_subject_get_int(&radio_rf_gain_subject), lv_tick_get());
    show_turned_value();
}

void RadioModel::on_console_tick() {
    const uint32_t now = lv_tick_get();
    const radio::ConsoleMessage turned = cat_take_console_message();
    // The keyer of the display follows the speed knob at the console
    if constexpr (kRemoteBuilt) {
        if (turned.kind == radio::ConsoleMessage::Kind::Value && turned.control == radio::Control::KeyingSpeed) {
            lv_subject_set_int(&radio_cw_speed_subject, turned.value);
        }
    }
    adjust_.console(turned, now);
    adjust_.tick(now);
    show_turned_value();
    ask_while_transmitting();
    if (history_.tick(now)) notify(Part::SignalHistory);
}

bool RadioModel::close_turned_value() {
    if (!adjust_.close(lv_tick_get())) return false;
    ask("UIMN0;");
    show_turned_value();
    return true;
}

void RadioModel::show_turned_value() {
    const auto now_shown = adjust_.shown();
    if (now_shown == turned_value_) return;
    turned_value_ = now_shown;
    notify(Part::TurnedValue);
}
