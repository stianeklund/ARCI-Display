# Add sources from ui, gfx, and radio subdirectories within the 'main' component.
# C++ sources for UI (excluding fonts which are auto-generated C)
file(GLOB_RECURSE SRC_UI_CPP "ui/*.cpp")
# Fonts of the UI: each board only gets its own sizes
if(CONFIG_IDF_TARGET_ESP32P4)
    file(GLOB SRC_UI_FONTS "ui/theme/fonts/1280x720/*.c")
else()
    file(GLOB SRC_UI_FONTS "ui/theme/fonts/800x480/*.c")
endif()
# Graphics subsystem (C++)
file(GLOB_RECURSE SRC_GFX "gfx/*.cpp")
# Radio subjects and state management (C++)
file(GLOB_RECURSE SRC_RADIO "radio/*.cpp")

# Define all source files for the main component.
# Core application sources (C++)
set(SOURCES
    "main.cpp"
    "ntp_client.cpp"
    "wifi_init.cpp"
    "uart.cpp"
    "cat_parser.cpp"
    "cat_polling.cpp"
    "cat_state.cpp"
    "screensaver.cpp"
    "settings_storage.cpp"
    "settings_boot.cpp"
    "macro_library.cpp"
    "antenna_control.cpp"
    "antenna_link.cpp"
    "websocket_client.cpp"
    "memory_monitor.cpp"
    ${SRC_UI_CPP}
    ${SRC_UI_FONTS}
    ${SRC_GFX}
    ${SRC_RADIO}
)

if(CONFIG_CAT_SHARES_LOG_PORT)
    list(APPEND SOURCES "log_over_cat.cpp")
endif()

# The screens of the client of a radio unit, and the client behind them
if(CONFIG_RRC_CLIENT)
    list(APPEND SOURCES "remote/remote_rrc.cpp" "remote/remote_view.cpp" "remote/remote_cw.cpp")
endif()

# Define include directories for the main component.
# These paths are relative to this CMakeLists.txt file.
set(INCLUDE_DIRS
    "."     # For headers in 'main/' (e.g., cat_parser.h, ntp_client.h)
    "ui"    # For headers in 'main/ui/' (e.g., ui.h if it's there)
    "gfx"   # For headers in 'main/gfx/' (e.g., lcd_init.h)
    "radio" # For headers in 'main/radio/' (e.g., radio_subjects.h)
    # Add more component-local include directories as needed
)

# List the components that 'main' depends on.
# These are typically IDF components or other components in your project (like managed components).
set(COMPONENT_REQUIRES
    "esp_system"
    "nvs_flash"
    "esp_wifi"
    "esp_event"
    "freertos"
    "esp_timer"
    "esp_hw_support"
    "mdns"
    "espressif__cjson"
    "esp_lcd"
    "espressif__esp_lcd_touch"
    "lvgl__lvgl"
    "espressif__esp_websocket_client"
    "esp_driver_uart"
    "esp_driver_ledc"
    "spi_flash"
    "esp_hal_mspi"
    "sound_scope"  # Only the header but with the client on the ESP32-P4
)

# Target-specific dependencies. IDF_TARGET, not CONFIG_: requirements are read before the configuration.
if(IDF_TARGET STREQUAL "esp32p4")
    list(APPEND COMPONENT_REQUIRES
        "waveshare__esp_lcd_hx8394"
        "rrc_client"  # Only started with CONFIG_RRC_CLIENT
    )
endif()

# Add the project's 'test' directory to the include paths for the main component
# when compiling its sources (including the test sources).
list(APPEND INCLUDE_DIRS
    "${CMAKE_PROJECT_DIR}../test"
)
# Add 'unity' as a requirement for the main component because it now includes unit tests.
list(APPEND COMPONENT_REQUIRES
    "unity"
)

# Register the main component with the ESP-IDF build system.
idf_component_register(SRCS ${SOURCES}
                    INCLUDE_DIRS ${INCLUDE_DIRS}
                    REQUIRES ${COMPONENT_REQUIRES})

# Suppress warnings promoted to errors by newer GCC in ESP-IDF:
# - missing-field-initializers: valid {0} zero-init and partial designated initializers
# - deprecated-enum-enum-conversion: LVGL's LV_PART_x | LV_STATE_x pattern in generated UI code (C++ only)
target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wno-missing-field-initializers
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-deprecated-enum-enum-conversion>)
