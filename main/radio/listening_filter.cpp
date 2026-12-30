#include "listening_filter.h"

#include <algorithm>
#include <cmath>
#include <span>

#include "filter_commands.h"

namespace radio {
namespace {

enum Group { kSsb, kSsbData, kCw, kFsk, kAm, kNone = -1 };

constexpr int kFar = 100'000;  // Beyond every step: the nearest to it is the last one
constexpr int kMiddleShift = 1500;
constexpr int kLowestCenterHz = 300;  // The lowest CW shift and pitch of the radio
constexpr int kCutStep = 50, kShiftStep = 10;
constexpr int kWidths[] = {50, 80, 100, 150, 200, 250, 300, 400, 500, 600, 800, 1000, 1500, 2000, 2500};

// As the radio itself keeps its filters apart
Group group_of(const FilterReadings &r) {
    switch (r.cat_mode > 10 ? r.cat_mode - 10 : r.cat_mode) {
        case 1:
        case 2: return r.data || r.cat_mode > 10 ? kSsbData : kSsb;
        case 3:
        case 7: return kCw;
        case 6:
        case 9: return kFsk;
        case 5: return kAm;
        default: return kNone;
    }
}

bool has_cuts(FilterKind kind) { return has_control(kind, FilterControl::LowCut); }

std::span<const FilterCommand> commands_of(FilterKind kind) {
    static constexpr FilterCommand kCuts[] = {FilterCommand::SL, FilterCommand::SH};
    static constexpr FilterCommand kWidthAndShift[] = {FilterCommand::FW, FilterCommand::IS};
    if (kind == FilterKind::Cw) return kWidthAndShift;
    if (kind == FilterKind::Fsk) return std::span(kWidthAndShift).first(1);
    return kCuts;
}

FilterControl control_of(FilterKind kind, FilterCommand command) {
    for (const FilterControl control : {FilterControl::LowCut, FilterControl::HighCut, FilterControl::Width}) {
        if (has_control(kind, control) && command_of(kind, control) == command) return control;
    }
    return FilterControl::Shift;
}

ListeningEdges heard_of(int low_hz, int high_hz) {
    const int low = std::clamp<int>(low_hz, ListeningFilter::kLowestHz, ListeningFilter::kHighestHz - ListeningFilter::kNarrowestHz);
    const int high = std::clamp<int>(high_hz, low + ListeningFilter::kNarrowestHz, ListeningFilter::kHighestHz);
    return {static_cast<uint16_t>(low), static_cast<uint16_t>(high)};
}

std::optional<ListeningEdges> edges_of(const ListeningState::Place &place) {
    if (place.high_hz <= 0) return {};
    return heard_of(place.low_hz, place.high_hz);
}

int nearest_width(int hz) {
    return *std::ranges::min_element(kWidths, {}, [hz](int width) { return std::abs(width - hz); });
}

// The next width of the table above or below. The last one stays
int next_width(int width, int way) {
    if (way > 0) {
        const auto *next = std::ranges::upper_bound(kWidths, width);
        return next == std::end(kWidths) ? width : *next;
    }
    const auto *next = std::ranges::lower_bound(kWidths, width);
    return next == std::begin(kWidths) ? width : *(next - 1);
}

int rounded(float value, int step) { return static_cast<int>(std::lround(value / static_cast<float>(step))) * step; }

}  // namespace

void ListeningFilter::restore(const ListeningState &state) {
    state_ = state;
    if (state_.last >= ListeningState::kPlaces) state_.last = 0;
}

std::optional<ListeningFilter::Key> ListeningFilter::key_now() const {
    const FilterReadings &r = radio_.readings;
    if (r.cat_mode <= 0) return {};
    const Group group = group_of(r);
    Key key = {.kind = filter_kind(r), .listens = on() && radio_.call};
    if (group == kNone) return key;
    if (r.filter != 1 && r.filter != 2) return {};
    key.place = group * 2 + r.filter - 1;
    key.wide = key.listens && group == kSsb && has_cuts(key.kind) && radio_.wide_view;
    return key;
}

bool ListeningFilter::offered() const { return radio_.heard && radio_.call && group_of(radio_.readings) != kNone; }

void ListeningFilter::tick(uint32_t now_ms, const Radio &radio) {
    radio_ = radio;
    if (!radio_.heard) {  // What was asked or set may be lost, and it can be another place afterwards
        visited_.reset();
        held_.reset();
        phase_ = Phase::Rest;
        seen_ = {};
        update();
        return;
    }
    FilterReadings readings = radio_.readings;
    readings.notch = readings.notch_position = -1;
    if (readings != seen_) {
        seen_ = readings;
        changed_ms_ = now_ms;
    }
    if (const std::optional<Key> key = key_now(); key && key != visited_) visit(*key);
    update();  // The speaker first, and the radio after it
    if (radio_.may_change) {
        work(now_ms);
    } else {
        since_ms_ = now_ms;  // What waits goes on afterwards
    }
}

void ListeningFilter::visit(const Key &key) {
    if (visited_ && visited_->place >= 0 && visited_->place != key.place) capture_ = false;
    // Only Key::wide differs. Not when the radio is half opened: then all of it is sent again
    const bool same = visited_ && visited_->place == key.place && visited_->kind == key.kind &&
                      visited_->listens == key.listens;
    reopen_ = same && (reopen_ || phase_ != Phase::Set);
    visited_ = key;
    held_.reset();
    phase_ = Phase::Rest;
    count_ = next_ = 0;
    if (key.place < 0) return;
    if (key.listens) state_.last = static_cast<uint8_t>(key.place);
    if (key.listens || state_.places[key.place].opened) phase_ = Phase::Ask;
}

// One step at most sends a message
void ListeningFilter::work(uint32_t now_ms) {
    if (phase_ == Phase::Wait) {
        const bool settled = radio_.answered && complete() && now_ms - changed_ms_ >= kSettleMs &&
                             now_ms - since_ms_ >= kAnswerWaitMs;
        if (!settled) return;
        act();
        update();  // The speaker has its filter before the radio is opened
    }
    if (phase_ == Phase::Confirm) finish(now_ms);
    if (phase_ == Phase::Rest) return;
    if (sent_ms_ && now_ms - *sent_ms_ < kIntervalMs) return;

    if (phase_ == Phase::Ask) {
        const std::span<const FilterCommand> commands = commands_of(visited_->kind);
        if (!send(question(commands[next_]), now_ms)) return;
        if (++next_ < static_cast<int>(commands.size())) return;
        phase_ = Phase::Wait;
        since_ms_ = now_ms;
    } else if (phase_ == Phase::Set) {
        if (!send(set_command(orders_[next_].command, orders_[next_].value).data(), now_ms)) return;
        if (!giving_back_) state_.places[visited_->place].opened = opening();
        if (++next_ < count_) return;
        phase_ = Phase::Confirm;
        since_ms_ = now_ms;
        next_ = 0;
    } else if (next_ < count_ && now_ms - since_ms_ >= kAskAfterMs) {
        if (send(question(orders_[next_].command), now_ms)) next_++;
    }
}

bool ListeningFilter::send(const char *message, uint32_t now_ms) {
    sent_ms_ = now_ms;  // A full queue is not tried more often either
    return send_(message);
}

bool ListeningFilter::complete() const {
    const FilterReadings &r = radio_.readings;
    return filter_view(r).known() && (visited_->kind != FilterKind::Cw || r.shift_hz > 0);
}

void ListeningFilter::order(int low_hz, int high_hz) {
    count_ = next_ = 0;
    for (const FilterCommand command : commands_of(visited_->kind)) {
        const FilterControl control = control_of(visited_->kind, command);
        int hz = high_hz - low_hz;  // The width
        if (control == FilterControl::LowCut) hz = low_hz;
        if (control == FilterControl::HighCut) hz = high_hz;
        if (control == FilterControl::Shift) hz = low_hz + (high_hz - low_hz) / 2;
        orders_[count_++] = {command, nearest_value(visited_->kind, control, hz)};
    }
}

// Above the end of a voice an SSB waterfall is mostly empty, and what is there would leave less room for the voice. The
// operator can ask for that room all the same. With DATA not: the picture of FT8 would only get narrower. A radio that
// is open wider than a voice for the operator's own filter stays so
uint8_t ListeningFilter::opening() const {
    const ListeningState::Place &place = state_.places[visited_->place];
    if (place.opened == ListeningState::kWidest) return ListeningState::kWidest;
    const int group = visited_->place / 2;
    const bool cuts = has_cuts(visited_->kind);
    const bool wide = radio_.wide_view && cuts && group == kSsb;
    if (place.opened == ListeningState::kForVoice && !wide) return ListeningState::kForVoice;
    // Also back from the wide view, where the listening filter may reach past the end of a voice by now
    const bool voice = cuts && (group == kSsb || group == kSsbData) && place.high_hz <= kVoiceEndHz;
    if (wide && (place.opened != ListeningState::kNotOpened || voice)) return ListeningState::kForWideView;
    return voice ? ListeningState::kForVoice : ListeningState::kWidest;
}

// Low cut lowest and high cut high. Else the widest, the shift in the middle, in CW at the pitch
void ListeningFilter::order_open(uint8_t how) {
    if (has_cuts(visited_->kind)) {
        order(0, how == ListeningState::kForVoice ? kVoiceEndHz : kFar);
        return;
    }
    const int center = visited_->kind == FilterKind::Cw ? filter_view(radio_.readings).pitch_hz : kMiddleShift;
    order(center - kFar, center + kFar);
}

// Of the orders only those of which the radio still has the value it was opened with: what the operator has set since
// then is kept
void ListeningFilter::keep_opened_orders() {
    const std::array<Order, 2> wanted = orders_;
    const int wanted_count = count_;
    order_open(state_.places[visited_->place].opened);
    const std::array<Order, 2> open = orders_;
    count_ = 0;
    for (int i = 0; i < wanted_count; i++) {
        if (value_of(radio_.readings, open[i].command) == open[i].value) orders_[count_++] = wanted[i];
    }
}

void ListeningFilter::act() {
    ListeningState::Place &place = state_.places[visited_->place];
    const FilterView view = filter_view(radio_.readings);
    giving_back_ = !visited_->listens;
    if (giving_back_) {
        order(place.low_hz, place.high_hz);
        keep_opened_orders();
        if (count_ == 0) place.opened = 0;
    } else {
        // Where the radio is still open its filter is not the one to take
        if (place.high_hz <= 0 || (capture_ && !place.opened)) {
            const int low = has_cuts(view.kind) ? view.low_hz : view.center_hz - view.width_hz / 2;
            place.low_hz = static_cast<int16_t>(low);
            place.high_hz = static_cast<int16_t>(has_cuts(view.kind) ? view.high_hz : low + view.width_hz);
        }
        order_open(opening());
        if (reopen_ && place.opened) {  // What the operator has set on the radio since it was opened is kept
            keep_opened_orders();
            const auto there = [this](const Order &o) { return value_of(radio_.readings, o.command) == o.value; };
            const auto end = std::remove_if(orders_.begin(), orders_.begin() + count_, there);
            count_ = static_cast<int>(end - orders_.begin());
        }
    }
    capture_ = false;
    next_ = 0;
    phase_ = count_ > 0 ? Phase::Set : Phase::Rest;
}

void ListeningFilter::finish(uint32_t now_ms) {
    if (now_ms - since_ms_ < kAskAfterMs) return;
    const bool confirmed = std::all_of(orders_.begin(), orders_.begin() + count_, [this](const Order &order) {
        return value_of(radio_.readings, order.command) == order.value;
    });
    if (!(confirmed && next_ == count_) && now_ms - since_ms_ < kConfirmMs) return;
    // Without the answer the radio may still be open: it is looked at again the next time
    if (giving_back_ && confirmed) state_.places[visited_->place].opened = 0;
    phase_ = Phase::Rest;
    update();
}

bool ListeningFilter::toggle() {
    if (!offered() || !radio_.may_change) return false;
    state_.on = !on();
    capture_ = on();
    held_.reset();
    // Switched off where the values are known, the radio gets all of them back at once
    const bool known = visited_ && visited_->place >= 0 && visited_->kind == filter_kind(radio_.readings) &&
                       phase_ != Phase::Ask && phase_ != Phase::Wait;
    if (!on() && known && state_.places[visited_->place].opened) {
        const ListeningState::Place &place = state_.places[visited_->place];
        visited_->listens = visited_->wide = false;  // As key_now() gives it from now on
        order(place.low_hz, place.high_hz);
        giving_back_ = true;
        phase_ = Phase::Set;
    }
    update();
    return true;
}

std::optional<ListeningEdges> ListeningFilter::wanted() const {
    if (!radio_.call) return {};
    if (!radio_.heard || !visited_) {  // Which place it is, is not known: what was heard stays
        if (heard_ || !on()) return heard_;
        return edges_of(state_.places[state_.last]);  // As after a start
    }
    if (visited_->place < 0) return {};
    const ListeningState::Place &place = state_.places[visited_->place];
    if (on()) return capture_ && !place.opened ? std::nullopt : edges_of(place);
    // Off: only until the radio there has its filter back
    return place.opened && working() ? edges_of(place) : std::nullopt;
}

void ListeningFilter::update() {
    const std::optional<ListeningEdges> edges = wanted();
    if (edges != heard_) {
        heard_ = edges;
        hear_(heard_);
    }
    const std::optional<FilterView> shown = view();
    if (shown && (!held_ || !ruler_.holds(*shown))) ruler_ = filter_ruler(*shown);
}

std::optional<FilterView> ListeningFilter::view() const {
    const FilterReadings &r = radio_.readings;
    if (!heard_ || group_of(r) == kNone) return {};
    const int width = heard_->high_hz - heard_->low_hz;
    FilterView shown = {.kind = filter_kind(r),
                        .low_hz = heard_->low_hz,
                        .high_hz = heard_->high_hz,
                        .width_hz = width,
                        .center_hz = heard_->low_hz + width / 2,
                        .pitch_hz = filter_view(r).pitch_hz};
    // Without cuts the width and the center are as they are wanted, also where an end cuts what is heard
    const ListeningState::Place &place = state_.places[visited_ && visited_->place >= 0 ? visited_->place : state_.last];
    if (!has_cuts(shown.kind) && edges_of(place) == heard_) {
        shown.width_hz = place.high_hz - place.low_hz;
        shown.center_hz = place.low_hz + shown.width_hz / 2;
    }
    return shown;
}

// ---- Changes by the operator

ListeningState::Place *ListeningFilter::editable() {
    const bool here = on() && radio_.heard && radio_.call && radio_.may_change && visited_ && visited_->place >= 0;
    if (!here) return nullptr;
    ListeningState::Place &place = state_.places[visited_->place];
    return place.high_hz <= 0 || (capture_ && !place.opened) ? nullptr : &place;
}

void ListeningFilter::set_edges(int low_hz, int high_hz) {
    ListeningState::Place &place = state_.places[visited_->place];
    place.low_hz = static_cast<int16_t>(low_hz);
    place.high_hz = static_cast<int16_t>(high_hz);
    update();
}

void ListeningFilter::set_low(int hz) {
    const ListeningEdges edges = *edges_of(state_.places[visited_->place]);
    set_edges(std::clamp<int>(hz, kLowestHz, std::max<int>(kLowestHz, edges.high_hz - kBetweenCuts)), edges.high_hz);
}

// Not above what the radio lets through
void ListeningFilter::set_high(int hz) {
    const ListeningState::Place &place = state_.places[visited_->place];
    const ListeningEdges edges = *edges_of(place);
    const int highest = place.opened == ListeningState::kForVoice ? kVoiceEndHz : kHighestHz;
    set_edges(edges.low_hz, std::clamp<int>(hz, std::min<int>(edges.low_hz + kBetweenCuts, highest), highest));
}

// Kept as they are wanted: what reaches past an end is cut from what is heard only
void ListeningFilter::set_around(int center_hz, int width_hz) {
    set_edges(center_hz - width_hz / 2, center_hz - width_hz / 2 + width_hz);
}

// A narrow filter stops at an end with its width whole. A wider one goes on down to where the radio itself can set its
// filter. From a center that is past these already it never jumps
void ListeningFilter::shift_to(int center_hz) {
    const ListeningState::Place &place = state_.places[visited_->place];
    const int width = place.high_hz - place.low_hz, center = place.low_hz + width / 2;
    const int lowest = std::min({kLowestHz + width / 2, kLowestCenterHz, center});
    const int highest = std::max(kHighestHz - (width - width / 2), center);
    set_around(std::clamp(center_hz, lowest, highest), width);
}

void ListeningFilter::turn_width(int clicks) {
    const ListeningState::Place *place = editable();
    if (place == nullptr) return;
    if (has_cuts(visited_->kind)) {
        set_low(edges_of(*place)->low_hz / kCutStep * kCutStep + clicks * kCutStep);
        return;
    }
    const int before = place->high_hz - place->low_hz;
    int width = before;
    for (int i = 0; i < std::abs(clicks); i++) width = next_width(width, clicks);
    set_around(place->low_hz + before / 2, width);
}

void ListeningFilter::turn_shift(int clicks, int speed) {
    const ListeningState::Place *place = editable();
    if (place == nullptr) return;
    if (has_cuts(visited_->kind)) {
        set_high(edges_of(*place)->high_hz / kCutStep * kCutStep + clicks * kCutStep);
        return;
    }
    shift_to(place->low_hz + (place->high_hz - place->low_hz) / 2 + clicks * speed * kShiftStep);
}

void ListeningFilter::reset() {
    if (editable() == nullptr) return;
    const int pitch = filter_view(radio_.readings).pitch_hz;  // With FSK where its tones are
    switch (static_cast<Group>(visited_->place / 2)) {
        case kSsb: set_edges(300, 2700); break;
        case kSsbData: set_edges(250, 2750); break;
        case kAm: set_edges(100, 3000); break;
        case kCw:
        case kFsk: set_around(pitch, 500); break;
        case kNone: break;
    }
}

// ---- A finger

// The cuts as they are heard, the width and the center as they are wanted
int ListeningFilter::value_of_held(const ListeningState::Place &place) const {
    const int width = place.high_hz - place.low_hz;
    switch (*held_) {
        case FilterControl::LowCut: return edges_of(place)->low_hz;
        case FilterControl::HighCut: return edges_of(place)->high_hz;
        case FilterControl::Width: return width;
        default: return place.low_hz + width / 2;
    }
}

void ListeningFilter::hold(FilterControl control) {
    const ListeningState::Place *place = editable();
    if (place == nullptr || control == FilterControl::Notch) return;
    held_ = control;
    base_value_ = static_cast<float>(value_of_held(*place));
    base_distance_ = distance_ = per_hz_ = 0;
    held_center_ = place->low_hz + (place->high_hz - place->low_hz) / 2;
}

void ListeningFilter::pull(float distance, float per_hz) {
    const ListeningState::Place *place = editable();
    if (!held_ || place == nullptr) return;
    if (per_hz_ != 0 && per_hz != per_hz_) {  // Another ruler: the value stays under the finger
        base_value_ = static_cast<float>(value_of_held(*place));
        base_distance_ = distance_;
    }
    per_hz_ = per_hz;
    distance_ = distance;
    const float value = base_value_ + (distance - base_distance_) / per_hz;
    switch (*held_) {
        case FilterControl::LowCut: set_low(rounded(value, kCutStep)); break;
        case FilterControl::HighCut: set_high(rounded(value, kCutStep)); break;
        case FilterControl::Width: set_around(held_center_, nearest_width(static_cast<int>(std::lround(value)))); break;
        default: shift_to(rounded(value, kShiftStep)); break;
    }
}

}  // namespace radio
