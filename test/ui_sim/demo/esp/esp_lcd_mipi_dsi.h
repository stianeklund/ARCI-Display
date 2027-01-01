#pragma once

#include "esp_err.h"
#include "esp_lcd_types.h"

esp_err_t esp_lcd_dpi_panel_get_frame_buffer(esp_lcd_panel_handle_t panel, uint32_t count, void **buffer);
