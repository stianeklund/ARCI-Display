// Keeps ARCI at the user's choice for Auto filter A/B, also after ARCI started again. LVGL task only.
#pragma once

// Call it once, after settings_boot() and the start of the radio model
void filter_choice_keep();
