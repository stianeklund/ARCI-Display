# For more information about build system see
# https://docs.espressif.com/projects/esp-idf/en/latest/api-guides/build-system.html
# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.11)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
add_compile_options("-Wno-format")
# Changed areas LVGL can keep for one picture. With its 32 a new band and mode would draw the whole screen again.
# For every file, because the size of lv_display_t depends on it
add_compile_definitions(LV_INV_BUF_SIZE=64)

# The boards need different components, so each chip has its own lock file
idf_build_set_property(DEPENDENCIES_LOCK dependencies.lock.${IDF_TARGET})

project(ARCI-Display)
