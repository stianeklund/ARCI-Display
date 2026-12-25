#include "pick.h"

namespace radio {

Pick no_change(const ChoiceState &state) {
    return {.values = state.touch.values, .cat_mode = state.touch.cat_mode, .agc = state.agc};
}

void add_commands(Pick &pick, std::string_view commands) {
    const size_t used = std::string_view(pick.commands.data()).size();
    if (used + commands.size() < pick.commands.size()) commands.copy(pick.commands.data() + used, commands.size());
}

Pick send_commands(const ChoiceState &state, std::string_view commands) {
    Pick result = no_change(state);
    result.kind = TouchResult::Kind::Send;
    add_commands(result, commands);
    return result;
}

Pick refuse(const ChoiceState &state, const char *message) {
    Pick result = no_change(state);
    result.message = message;
    return result;
}

std::optional<Pick> refused(Touch key, const ChoiceState &state) {
    using Kind = TouchResult::Kind;
    Kind kind = Kind::Nothing;
    if (!state.touch.link) {
        kind = Kind::LinkLost;
    } else if (state.touch.locked) {
        kind = Kind::Locked;
    } else if (!choice_stays_open(key, state.touch)) {
        kind = Kind::OnAir;
    }
    if (kind == Kind::Nothing) return {};
    Pick result = refuse(state, refusal_text(kind));
    result.kind = kind;
    return result;
}

}  // namespace radio
