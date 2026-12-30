// The receive filter of the radio in the form the large filter draws it.
#pragma once

#include <optional>

#include "main_screen/large_filter_layout.h"
#include "radio/filter_editor.h"

// The listening filter, while it is what is heard: see radio/listening_filter.h
struct HeardFilter {
    radio::FilterView view;
    radio::FilterRuler ruler;
};

// active: what is being changed, or was changed a moment ago. The notch is always active while its strip is open.
// A notch that is active has its place on the ruler. Another one far away, left over from another mode, is left out.
// With heard the picture is of that filter, and the one of the radio stands as an outline behind it
ui::LargeFilterData large_filter_data(const radio::FilterEditor &editor, ui::LargeFilterData::Form form,
                                      std::optional<radio::FilterControl> active, bool solid,
                                      const std::optional<HeardFilter> &heard = {});

radio::FilterControl control_of(ui::FilterHandle handle);  // Not for None
