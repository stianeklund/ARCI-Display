#include "main_screen/function_row.h"

namespace ui {
namespace {

constexpr std::array<const char *, main_layout::kColumns> kUsualWords = {"VOX", "XVTR",  "AT", "PROC", "PRE",
                                                                         "ATT", "NOTCH", "NR", "NB"};

LampState without_link(LampState state) {
    return state == LampState::On || state == LampState::OnWithoutEffect ? LampState::Off : state;
}

}  // namespace

void FunctionRow::create(lv_obj_t *screen, Callback<FunctionKey> on_press) {
    create_part(screen, {0, main_layout::kWordsTouchY, kWidth, main_layout::kWordsTouchHeight});
    for (size_t i = 0; i < words_.size(); i++) words_[i].create(obj(), static_cast<FunctionKey>(i), on_press);
}

void FunctionRow::show(const FunctionRowValues &values) {
    const bool off = values.radio == RadioState::Off, link_lost = values.radio == RadioState::NoLink;
    lv_obj_set_hidden(obj(), off);
    if (off) return;
    const bool answers = !link_lost && !values.strip_open;
    for (size_t i = 0; i < words_.size(); i++) {
        const auto &[state, text] = values.words[i];
        // AT keeps its touch: only there can the display start the tuner
        const bool touch = answers && (values.touch == FunctionTouch::TouchKeys || static_cast<FunctionKey>(i) == FunctionKey::Tuner);
        words_[i].show(text != nullptr ? text : kUsualWords[i], link_lost ? without_link(state) : state, touch);
    }
}

}  // namespace ui
