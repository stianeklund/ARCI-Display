# Test of the board as a USB sound card, on its own: idf.py -C test/usb_audio_board -B <build folder> build
cmake_minimum_required(VERSION 3.20)

set(EXTRA_COMPONENT_DIRS ../../components/board_audio ../../components/usb_audio)
# The configuration stays with the build, so two boards do not share one
set(SDKCONFIG ${CMAKE_BINARY_DIR}/sdkconfig)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(usb_audio_board)
