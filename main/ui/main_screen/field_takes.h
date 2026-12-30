// What the field shows over the top panel, so that the panel can make room. Only with the frequency up there.
#pragma once

namespace ui {

struct FieldTakes {
    bool message = false;
    bool second = false;  // The second frequency, or the name of a memory channel in its place

    bool operator==(const FieldTakes &) const = default;
};

}  // namespace ui
