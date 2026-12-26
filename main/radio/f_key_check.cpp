#include "f_key_check.h"

#include <algorithm>
#include <cstdio>
#include <string_view>

namespace radio {

void FKeyCheck::start(uint32_t now_ms) {
    *this = {};
    running_ = true;
    ask_now_ = true;
    waiting_since_ = now_ms;
}

void FKeyCheck::stop() { *this = {}; }

void FKeyCheck::places(const KeyPlaces &places, uint32_t now_ms) {
    if (!running_) return;
    if (places_told_ && std::equal(on_keys_.begin(), on_keys_.end(), places.begin())) return;
    if (complete()) waiting_since_ = now_ms;
    std::copy_n(places.begin(), on_keys_.size(), on_keys_.begin());
    places_told_ = true;
    ask_now_ = true;
}

void FKeyCheck::macro(uint8_t id) {
    if (running_ && id >= 1 && id <= kMacroCount) told_.set(id - 1);
}

FKeyCheck::Ids FKeyCheck::missing() const {
    Ids ids;
    for (const uint8_t id : on_keys_) {
        if (id >= 1 && id <= kMacroCount) ids.set(id - 1);
    }
    return ids & ~told_;
}

MacroFrame FKeyCheck::next(uint32_t now_ms) {
    MacroFrame message;
    if (!running_ || complete() || (!ask_now_ && now_ms - asked_at_ < kAskAgainMs)) return message;
    ask_now_ = false;
    asked_at_ = now_ms;
    if (!places_told_) {
        std::snprintf(message.text, sizeof message.text, "MXA;");
        return message;
    }
    constexpr size_t kQuestionSize = std::string_view("MXR01;").size();
    static_assert(kKeys * kQuestionSize <= kMacroMessageMax);
    const Ids ids = missing();
    size_t length = 0;
    for (int id = 1; id <= kMacroCount; ++id) {
        if (!ids[id - 1]) continue;
        std::snprintf(message.text + length, sizeof message.text - length, "MXR%02d;", id);
        length += kQuestionSize;
    }
    return message;
}

FKeyCheck::Answers FKeyCheck::answers(uint32_t now_ms) const {
    if (complete()) return Answers::All;
    return running_ && now_ms - waiting_since_ >= kNoAnswerMs ? Answers::Missing : Answers::Waiting;
}

}  // namespace radio
