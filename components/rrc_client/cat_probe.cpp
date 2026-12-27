#include "cat_probe.h"

#include <algorithm>

namespace rrc {
namespace {

// What each question is answered with: the two letters, the digits of the first parameter, then up to the length
struct Question {
    std::string_view ask;
    size_t length;
    size_t digits;
};

constexpr std::array<Question, 3> kQuestions = {{
    {.ask = "ID;", .length = 6, .digits = 3},
    {.ask = "FA;", .length = 14, .digits = 11},
    {.ask = "IF;", .length = 38, .digits = 11},
}};

constexpr size_t kLetters = 2;

bool shaped_as(std::string_view text, const Question &question) {
    if (text.size() != question.length) {
        return false;
    }
    const std::string_view digits = text.substr(kLetters, question.digits);
    return std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; });
}

}  // namespace

std::string_view CatProbe::ask() {
    if (pending_ >= 0) {
        ++counts_.timeouts;
    }
    pending_ = static_cast<int>(next_);
    next_ = (next_ + 1) % kQuestions.size();
    ++counts_.asked;
    return kQuestions[pending_].ask;
}

void CatProbe::answer(std::span<const uint8_t> data) {
    for (const uint8_t byte : data) {
        if (length_ < text_.size()) {
            text_[length_++] = static_cast<char>(byte);
        } else {
            too_long_ = true;
        }
        if (byte != ';') {
            continue;
        }
        if (!too_long_) {
            message({text_.data(), length_});
        }
        length_ = 0;
        too_long_ = false;
    }
}

void CatProbe::message(std::string_view text) {
    if (pending_ < 0) {
        return;
    }
    const Question &question = kQuestions[pending_];
    if (text == "?;") {
        ++counts_.bad;
    } else if (text.substr(0, kLetters) != question.ask.substr(0, kLetters)) {
        return;
    } else if (shaped_as(text, question)) {
        ++counts_.answered;
    } else {
        ++counts_.bad;
    }
    pending_ = -1;
}

}  // namespace rrc
