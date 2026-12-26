#include "settings/question.h"

#include <cstdio>

namespace ui {
namespace {

constexpr float kLeft = kWidth / 2 - 280, kTextWidth = 540;
constexpr float kLinePitch = 34;
constexpr float kKeyY = 284, kKeyWidth = 240, kKeyHeight = 72;

}  // namespace

void Question::create(lv_obj_t *screen, const Texts &texts, Action yes, Action cancel) {
    create_cover(screen, "", kWidth - 16);
    words_.create(obj(), texts);
    cancel_.create(obj(), {kLeft, kKeyY, kKeyWidth, kKeyHeight});
    cancel_.set_text("CANCEL", TextSize::k22);
    cancel_.set_action(Trigger::Press, cancel);
    yes_.create(obj(), {kLeft + 320, kKeyY, kKeyWidth, kKeyHeight});
    yes_.set_text(texts.yes, TextSize::k22);
    yes_.set_look(KeyLook::Alarm);
    yes_action_ = yes;
    pause_.start();
    yes_.set_action(Trigger::Press, {[](void *context) {
                                         const Question &question = *static_cast<Question *>(context);
                                         const Action yes = question.yes_action_;  // It can delete the question
                                         if (!question.pause_.active()) yes();
                                     },
                                     this});
}

void Question::Words::create(lv_obj_t *parent, const Texts &texts) {
    title_ = split_lines(texts.title, kTextWidth, TextSize::k28);
    std::snprintf(note_, sizeof note_, "%s", texts.note);
    create_part(parent, {kLeft, 130, kWidth - 2 * kLeft, 120});
}

void Question::Words::draw(Painter &painter) const {
    const float last = note_[0] != 0 ? 190 : 212;
    for (int i = 0; i < title_.count; i++) {
        painter.text(title_.text[i], kLeft, last - (title_.count - 1 - i) * kLinePitch, {.size = TextSize::k28});
    }
    painter.text(note_, kLeft, 228, {.size = TextSize::k20, .color = color::kIdle});
}

}  // namespace ui
