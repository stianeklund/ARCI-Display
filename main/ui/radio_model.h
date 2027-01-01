// The present state of the radio for every screen: meters, transmit, frequencies, the link, and the value being
// turned at the console. Lives from the start to the end, so a screen can be created and deleted at any time.
// LVGL task only.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "esp_err.h"
#include "lvgl.h"
#include "radio/adjust_state.h"
#include "radio/last_transmission.h"
#include "radio/link_monitor.h"
#include "radio/meter_ballistics.h"
#include "radio/mode_queries.h"
#include "radio/radio_event.h"
#include "radio/signal_history.h"
#include "radio/start_questions.h"
#include "radio/transmit_watch.h"
#include "radio/tx_tracker.h"
#include "radio/vfo_view.h"

class RadioModel {
public:
    enum class Answers : uint8_t { None, ArciOnly, All };
    enum class Part : uint8_t { Meters, Transmit, Vfo, Link, TurnedValue, SignalHistory, Count };

    RadioModel() = default;
    RadioModel(const RadioModel &) = delete;
    RadioModel &operator=(const RadioModel &) = delete;

    // After radio_subjects_init(). Does nothing when the model already runs
    esp_err_t start();

    // The callback runs at once, and then each time this part changed. It ends with its owner
    void observe(Part part, lv_observer_cb_t callback, lv_obj_t *owner);

    radio::MeterBallistics::Dots meter_dots() const { return meters_.dots(); }
    radio::MeterBallistics::Fractions meter_fractions() const { return meters_.fractions(); }
    // Of the samples as they came, not of the bars. Part::SignalHistory tells when it changed
    const radio::SignalHistory::Columns &signal_history() const { return history_.columns(); }
    // Empty before the first one. Part::Transmit tells when it changed
    const std::optional<radio::LastTransmission::Result> &last_transmission() const { return last_tx_.result(); }
    const radio::TxTracker &transmit() const { return tx_; }
    // False: transmit() says receive, but the radio could be transmitting. Part::Transmit tells when it changed
    bool transmit_known() const;
    const radio::VfoView::Shown &vfo() const { return vfo_.shown(); }
    radio::LinkMonitor::State link() const { return link_.state(); }
    // Who answers a question of a screen. Also None while everything is asked, or soon will be: then no question is needed
    Answers answers() const;
    const std::optional<radio::Adjustment> &turned_value() const { return turned_value_; }
    std::optional<radio::Control> open_in_arci() const { return adjust_.open_in_arci(); }

    // The operator closes the value on the display. False when none was open
    bool close_turned_value();

    // Something else on the screen moves too, so the meters get less of each picture
    void set_screen_busy(bool busy) { meters_.set_busy(busy); }

private:
    bool create_timers();
    bool observe_radio();
    template <auto Method>
    lv_timer_t *every(uint32_t period_ms);
    template <auto Method>
    bool follow(lv_subject_t &subject);

    void on_event();
    void on_vfo_state();
    void on_memory_answer();
    void on_mode();
    void on_if_mode();
    void on_data_mode();
    void on_transverter();
    void on_notch();
    void on_af_gain();
    void on_rf_gain();
    void on_options();
    void on_updates();

    void on_meter_tick();
    void on_console_tick();
    void on_second();

    void sample(radio::Reading reading, int dots);
    void transmit_changed(bool changed);
    void check_link();
    void ask_while_transmitting();
    void watch_transmit();
    void show_transmit_known();
    void ask_for_mode();
    void show_vfo();
    void show_turned_value();
    void notify(Part part);

    radio::MeterBallistics meters_;
    radio::SignalHistory history_;
    radio::LastTransmission last_tx_;
    radio::TxTracker tx_;
    radio::TransmitWatch transmit_watch_;
    radio::LinkMonitor link_{0};
    radio::StartQuestions start_questions_;
    radio::AdjustState adjust_;
    radio::VfoView vfo_;
    radio::ModeQueries mode_queries_;

    std::array<lv_subject_t, static_cast<size_t>(Part::Count)> parts_ = {};
    lv_timer_t *meter_timer_ = nullptr;  // Stands still while no meter moves

    // What the screens were told last
    radio::MeterBallistics::Fractions shown_meters_;
    radio::VfoView::Shown shown_vfo_;
    std::optional<radio::Adjustment> turned_value_;

    int cat_mode_ = 0;
    bool transmitting_ = false;
    bool shown_transmit_known_ = false;
    bool meters_asked_ = false;  // In this transmission
    uint32_t transmitting_since_ = 0;
    uint32_t state_asked_at_ = 0;
};

// The one of this program
RadioModel &radio_model();
