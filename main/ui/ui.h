// Starts the user interface and changes between its two screens
#ifndef UI_H
#define UI_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

// After the subjects of the radio, the CAT transport and the antenna control
void ui_init(void);

// LVGL task only. The main screen lives from ui_init() to the end, the settings only while they are shown
void ui_show_main(void);
void ui_show_settings(void);

#ifdef __cplusplus
}
#endif

#endif  // UI_H
