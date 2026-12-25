#include "mode_queries.h"

namespace radio {
namespace {

enum class Kind { None, Voice, Cw, Fsk };  // Voice: the modes with low and high cut, and with DATA

constexpr Kind kind_of(int cat_mode) {
    switch (cat_mode) {
        case 1:  // LSB
        case 2:  // USB
        case 4:  // FM
        case 5:  // AM
            return Kind::Voice;
        case 3:  // CW
        case 7:  // CW-R
            return Kind::Cw;
        case 6:  // FSK
        case 9:  // FSK-R
            return Kind::Fsk;
        default: return Kind::None;
    }
}

}  // namespace

QueryList ModeQueries::update(int cat_mode, bool data) {
    QueryList list;
    const Kind kind = kind_of(cat_mode);
    if (kind == Kind::None) return list;

    const Kind before = kind_of(mode_);
    const bool mode_changed = cat_mode != mode_;
    const bool data_changed = data != data_;
    mode_ = cat_mode;
    data_ = data;

    if (kind == Kind::Voice && (mode_changed || data_changed)) {
        list.add("SH;");
        list.add("SL;");
    }
    if (!mode_changed) return list;

    if (kind == Kind::Voice) list.add("DA;");
    if (kind != Kind::Voice) list.add("FW;");
    if (kind == Kind::Cw) list.add("IS;");
    if (before == Kind::None || (kind == Kind::Cw) != (before == Kind::Cw)) list.add("VX;");
    return list;
}

}  // namespace radio
