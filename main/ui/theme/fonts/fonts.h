// Fonts of the new UI, made by tools/make_ui_fonts.py. The names carry the logical size of the design;
// each board only gets the files in its own pixel size.
#pragma once

#include "lvgl.h"
#include "sdkconfig.h"

#if CONFIG_IDF_TARGET_ESP32P4
#define UI_FONT_BOLD_16 ui_font_bold_24
#define UI_FONT_BOLD_18 ui_font_bold_27
#define UI_FONT_BOLD_20 ui_font_bold_30
#define UI_FONT_BOLD_22 ui_font_bold_33
#define UI_FONT_BOLD_24 ui_font_bold_36
#define UI_FONT_BOLD_28 ui_font_bold_42
#define UI_FONT_BOLD_40 ui_font_bold_60
#define UI_FONT_MEDIUM_16 ui_font_medium_24
#define UI_FONT_MEDIUM_18 ui_font_medium_27
#define UI_FONT_WIDE_16 ui_font_wide_24
#define UI_FONT_WIDE_18 ui_font_wide_27
#define UI_FONT_WIDE_20 ui_font_wide_30
#define UI_FONT_WIDE_22 ui_font_wide_33
#define UI_FONT_WIDE_24 ui_font_wide_36
#define UI_FONT_WIDE_26 ui_font_wide_39
#define UI_FONT_WIDE_28 ui_font_wide_42
#define UI_FONT_KEYS_32 ui_font_keys_48
#define UI_FONT_CLOCK ui_font_clock_60
#define UI_FONT_SYMBOLS_24 ui_font_symbols_36
#define UI_FONT_SYMBOLS_28 ui_font_symbols_42
#define UI_FONT_SYMBOLS_32 ui_font_symbols_48
#define UI_FONT_FREQUENCY_MAIN ui_font_freq_175
#define UI_FONT_FREQUENCY_SECOND ui_font_freq_101
#define UI_FONT_FREQUENCY_TOP ui_font_freq_122
#define UI_FONT_FREQUENCY_SMALL ui_font_freq_52
#else
#define UI_FONT_BOLD_16 ui_font_bold_16
#define UI_FONT_BOLD_18 ui_font_bold_18
#define UI_FONT_BOLD_20 ui_font_bold_20
#define UI_FONT_BOLD_22 ui_font_bold_22
#define UI_FONT_BOLD_24 ui_font_bold_24
#define UI_FONT_BOLD_28 ui_font_bold_28
#define UI_FONT_BOLD_40 ui_font_bold_40
#define UI_FONT_MEDIUM_16 ui_font_medium_16
#define UI_FONT_MEDIUM_18 ui_font_medium_18
#define UI_FONT_WIDE_16 ui_font_wide_16
#define UI_FONT_WIDE_18 ui_font_wide_18
#define UI_FONT_WIDE_20 ui_font_wide_20
#define UI_FONT_WIDE_22 ui_font_wide_22
#define UI_FONT_WIDE_24 ui_font_wide_24
#define UI_FONT_WIDE_26 ui_font_wide_26
#define UI_FONT_WIDE_28 ui_font_wide_28
#define UI_FONT_KEYS_32 ui_font_keys_32
#define UI_FONT_CLOCK ui_font_clock_40
#define UI_FONT_SYMBOLS_24 ui_font_symbols_24
#define UI_FONT_SYMBOLS_28 ui_font_symbols_28
#define UI_FONT_SYMBOLS_32 ui_font_symbols_32
#define UI_FONT_FREQUENCY_MAIN ui_font_freq_107
#define UI_FONT_FREQUENCY_SECOND ui_font_freq_62
#define UI_FONT_FREQUENCY_TOP ui_font_freq_73
#define UI_FONT_FREQUENCY_SMALL ui_font_freq_31
#endif

#ifdef __cplusplus
extern "C" {
#endif
LV_FONT_DECLARE(UI_FONT_BOLD_16)
LV_FONT_DECLARE(UI_FONT_BOLD_18)
LV_FONT_DECLARE(UI_FONT_BOLD_20)
LV_FONT_DECLARE(UI_FONT_BOLD_22)
LV_FONT_DECLARE(UI_FONT_BOLD_24)
LV_FONT_DECLARE(UI_FONT_BOLD_28)
LV_FONT_DECLARE(UI_FONT_BOLD_40)
LV_FONT_DECLARE(UI_FONT_MEDIUM_16)
LV_FONT_DECLARE(UI_FONT_MEDIUM_18)
LV_FONT_DECLARE(UI_FONT_WIDE_16)
LV_FONT_DECLARE(UI_FONT_WIDE_18)
LV_FONT_DECLARE(UI_FONT_WIDE_20)
LV_FONT_DECLARE(UI_FONT_WIDE_22)
LV_FONT_DECLARE(UI_FONT_WIDE_24)
LV_FONT_DECLARE(UI_FONT_WIDE_26)
LV_FONT_DECLARE(UI_FONT_WIDE_28)
LV_FONT_DECLARE(UI_FONT_KEYS_32)
LV_FONT_DECLARE(UI_FONT_CLOCK)
LV_FONT_DECLARE(UI_FONT_SYMBOLS_24)
LV_FONT_DECLARE(UI_FONT_SYMBOLS_28)
LV_FONT_DECLARE(UI_FONT_SYMBOLS_32)
LV_FONT_DECLARE(UI_FONT_FREQUENCY_MAIN)
LV_FONT_DECLARE(UI_FONT_FREQUENCY_SECOND)
LV_FONT_DECLARE(UI_FONT_FREQUENCY_TOP)
LV_FONT_DECLARE(UI_FONT_FREQUENCY_SMALL)
#ifdef __cplusplus
}
#endif
