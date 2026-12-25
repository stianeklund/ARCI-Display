#include "filter_editor.h"

#include <algorithm>
#include <cmath>

#include "filter_commands.h"

namespace radio {
namespace {

// Every mode has its own values, with DATA too. IF has numbers of its own for DATA
bool same_mode(const FilterReadings &a, const FilterReadings &b) {
    const auto mode = [](const FilterReadings &r) { return r.cat_mode > 10 ? r.cat_mode - 10 : r.cat_mode; };
    const auto data = [](const FilterReadings &r) { return r.data || r.cat_mode > 10; };
    return mode(a) == mode(b) && data(a) == data(b) && filter_kind(a) == filter_kind(b);
}

float travel_between(const FilterReadings &from, const FilterReadings &to, FilterControl control, float per_hz) {
    const float distance = std::abs(hz_of(to, control) - hz_of(from, control)) * per_hz;
    if (control == FilterControl::Notch) return distance;  // Its steps are too many for the least one
    return std::clamp(distance, FilterEditor::kLeastTravel, FilterEditor::kMostTravel);
}

}  // namespace

void FilterEditor::set_radio(const FilterReadings &readings) {
    const bool other = !same_mode(readings, radio_) || readings.filter != radio_.filter;
    radio_ = readings;
    if (other) {
        held_.reset();
        // Every mode has the same notch, so the radio may have got one that it has not told yet
        Change notch = changes_[static_cast<size_t>(FilterControl::Notch)];
        notch.forget_unsent();
        changes_ = {};
        changes_[static_cast<size_t>(FilterControl::Notch)] = notch;
    }
    for (Change &change : changes_) {
        if (change.step != Step::WaitForAnswer) continue;
        const int told = value_of(radio_, change.command);
        if (told == change.wanted || told != change.before) change = {};
    }
    update();
}

void FilterEditor::hold(FilterControl control) {
    held_ = control;
    pulled_ = value_at_ = per_hz_ = 0;
}

void FilterEditor::pull(float distance, float per_hz) {
    if (!held_) return;
    if (per_hz != per_hz_) value_at_ = pulled_;  // Another ruler: the value stays under the finger
    per_hz_ = per_hz;
    pulled_ = distance;
    while (true) {
        const int way = distance > value_at_ ? 1 : -1;
        const int next = next_value(shown_, *held_, way);
        if (next < 0) return;
        FilterReadings changed = shown_;
        set_value(changed, command_of(filter_kind(shown_), *held_), next);
        const float travel = travel_between(shown_, changed, *held_, per_hz);
        if (std::abs(distance - value_at_) < travel / 2 + std::min(kFirmly, travel / 2)) return;
        value_at_ += way * travel;
        change(*held_, next);
    }
}

void FilterEditor::release() {
    held_.reset();
    update();
}

void FilterEditor::step_notch(int steps) {
    if (manual_notch_hz(shown_) == 0) return;
    change(FilterControl::Notch, std::clamp(shown_.notch_position + steps, 0, kNotchPositions));
}

void FilterEditor::change(FilterControl control, int value) {
    const FilterCommand command = command_of(filter_kind(shown_), control);
    if (value == value_of(shown_, command)) return;
    Change &change = changes_[static_cast<size_t>(control)];
    change.command = command;
    change.wanted = value;
    change.step = change.sent == value ? Step::Ask : Step::Send;
    update();
}

bool FilterEditor::is_held(const Change &change) const {
    return held_ && &change == &changes_[static_cast<size_t>(*held_)];
}

void FilterEditor::tick(uint32_t now_ms, Send send) {
    for (Change &change : changes_) {
        if (change.step == Step::WaitForAnswer && now_ms - change.since_ms >= kAnswerMs) change = {};
    }
    update();
    if (last_message_ms_ && now_ms - *last_message_ms_ < kIntervalMs) return;

    for (Change &change : changes_) {
        const bool ask = change.step == Step::Ask && !is_held(change) && now_ms - change.since_ms >= kAskAfterMs;
        if (change.step != Step::Send && !ask) continue;
        last_message_ms_ = now_ms;  // A full queue is not tried more often either
        if (!send(ask ? question(change.command) : set_command(change.command, change.wanted).data())) return;

        if (ask) {
            change.before = value_of(radio_, change.command);
        } else {
            change.sent = change.wanted;
        }
        change.step = ask ? Step::WaitForAnswer : Step::Ask;
        change.since_ms = now_ms;
        return;
    }
}

void FilterEditor::Change::forget_unsent() {
    if (step != Step::Send) return;
    if (sent) {
        wanted = *sent;
        step = Step::Ask;
    } else {
        *this = {};
    }
}

void FilterEditor::cancel() {
    held_.reset();
    for (Change &change : changes_) change.forget_unsent();
    update();
}

bool FilterEditor::idle() const {
    return std::ranges::all_of(changes_, [](const Change &change) { return change.step == Step::Done; });
}

void FilterEditor::update() {
    shown_ = radio_;
    for (const Change &change : changes_) {
        if (change.step != Step::Done) set_value(shown_, change.command, change.wanted);
    }
    const FilterView view = filter_view(shown_);
    const int notch = manual_notch_hz(shown_);
    if (!held_ || !ruler_.holds(view)) ruler_ = filter_ruler(view);
    if (!held_ || !notch_ruler_.holds(view) || (notch > 0 && !notch_ruler_.holds(notch))) notch_ruler_ = notch_ruler(view, notch);
}

}  // namespace radio
