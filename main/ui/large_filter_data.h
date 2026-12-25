// The receive filter of the radio in the form the large filter draws it.
#pragma once

#include <optional>

#include "main_screen/large_filter_layout.h"
#include "radio/filter_editor.h"

// active: what is being changed, or was changed a moment ago. The notch is always active while its strip is open.
// A notch that is active has its place on the ruler. Another one far away, left over from another mode, is left out
ui::LargeFilterData large_filter_data(const radio::FilterEditor &editor, ui::LargeFilterData::Form form,
                                      std::optional<radio::FilterControl> active, bool solid);

radio::FilterControl control_of(ui::FilterHandle handle);  // Not for None
