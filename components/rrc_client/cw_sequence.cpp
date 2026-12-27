#include "cw_sequence.h"

#include <algorithm>
#include <cstdlib>
#include <string_view>

namespace rrc {
namespace {

// ' ' ends a character, '/' a word
constexpr std::string_view kPaddleText = "...- ...- ...-/- . ... -";
constexpr std::string_view kStraightText = "- . ... -";

constexpr uint32_t kDitMsAtOneWpm = 1200;

bool is_element(char c) {
    return c == '.' || c == '-';
}

}  // namespace

CwSequence::CwSequence(unsigned wpm) {
    const uint32_t dit = kDitMsAtOneWpm / wpm;
    const auto length = [dit](char element) { return element == '.' ? dit : 3 * dit; };
    // After an element comes a gap of one dit, which the pauses of characters and words include
    const auto space = [dit](char mark) { return mark == ' ' ? 2 * dit : 6 * dit; };

    uint32_t at = 0;
    uint32_t end = 0;  // Of the latest element
    for (size_t i = 0; i < kPaddleText.size(); ++i) {
        const char element = kPaddleText[i];
        if (!is_element(element)) {
            at += space(element);
            continue;
        }
        const KeyLine paddle = element == '.' ? KeyLine::kDot : KeyLine::kDash;
        const bool first = i == 0 || !is_element(kPaddleText[i - 1]);
        if (first || kPaddleText[i - 1] != element) {
            // A keyer at rest starts as the paddle closes; in a character it is still in the gap
            add_contact(first ? at : at - dit / 2, paddle, true);
        }
        if (i + 1 == kPaddleText.size() || kPaddleText[i + 1] != element) {
            add_contact(at + length(element) / 2, paddle, false);
        }
        add_element(at, length(element));
        end = at + length(element);
        at = end + dit;
    }

    at = end + kPauseMs;
    for (const char element : kStraightText) {
        if (!is_element(element)) {
            at += space(element);
            continue;
        }
        add_contact(at, KeyLine::kStraight, true);
        add_contact(at + length(element), KeyLine::kStraight, false);
        add_element(at, length(element));
        at += length(element) + dit;
    }
}

void CwSequence::add_contact(uint32_t ms, KeyLine line, bool closed) {
    if (contact_count_ < contacts_.size()) {
        contacts_[contact_count_++] = {.ms = ms, .line = line, .closed = closed};
    }
}

void CwSequence::add_element(uint32_t ms, uint32_t length_ms) {
    if (key_count_ + 2 <= key_.size()) {
        key_[key_count_++] = {.ms = ms, .down = true};
        key_[key_count_++] = {.ms = ms + length_ms, .down = false};
    }
}

CwTiming cw_timing(std::span<const CwEdge> ideal, std::span<const CwEdge> actual) {
    CwTiming timing;
    timing.in_order = actual.size() <= ideal.size();
    const size_t count = std::min(ideal.size(), actual.size());
    for (size_t i = 0; i < count; ++i) {
        const auto after_ideal = static_cast<int32_t>(ideal[i].ms - ideal[0].ms);
        const auto after_actual = static_cast<int32_t>(actual[i].ms - actual[0].ms);
        timing.largest_ms = std::max(timing.largest_ms, static_cast<uint32_t>(std::abs(after_actual - after_ideal)));
        timing.in_order = timing.in_order && ideal[i].down == actual[i].down;
    }
    return timing;
}

}  // namespace rrc
