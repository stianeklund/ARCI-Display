#include "macro_questions.h"

#include <cstdio>
#include <string_view>

namespace radio {

namespace {

constexpr int kRounds = 3;
constexpr int kIdsPerMessage = 10;
constexpr size_t kQuestionSize = std::string_view("MXR01;").size();
static_assert(kIdsPerMessage * kQuestionSize <= kMacroMessageMax);

}  // namespace

void MacroQuestions::ask_all() {
    open_.set();
    next_id_ = 1;
    rounds_left_ = kRounds;
}

void MacroQuestions::answered(uint8_t id) {
    if (id >= 1 && id <= kMacroCount) open_.reset(id - 1);
}

MacroFrame MacroQuestions::next() {
    MacroFrame message;
    int count = 0;
    while (count == 0 && rounds_left_ > 0 && open_.any()) {
        for (; next_id_ <= kMacroCount && count < kIdsPerMessage; ++next_id_) {
            if (!open_[next_id_ - 1]) continue;
            const size_t length = count++ * kQuestionSize;
            snprintf(message.text + length, sizeof(message.text) - length, "MXR%02d;", next_id_);
        }
        if (next_id_ > kMacroCount) {
            next_id_ = 1;
            --rounds_left_;
        }
    }
    return message;
}

}  // namespace radio
