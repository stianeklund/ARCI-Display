# Runs the logic of main/radio on the PC, without ESP-IDF and LVGL:
#   cmake -G Ninja -S test/radio -B <build folder> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
#   ninja -C <build folder> && ctest --test-dir <build folder> --output-on-failure
# Unity comes with ESP-IDF: set IDF_PATH, or give -DUNITY_DIR=<folder with unity.c>.
cmake_minimum_required(VERSION 3.20)
project(radio_tests C CXX)
set(CMAKE_CXX_STANDARD 20)

set(MAIN ${CMAKE_SOURCE_DIR}/../../main)
set(UNITY_DIR $ENV{IDF_PATH}/components/unity/unity/src CACHE PATH "Folder with unity.c")
add_library(unity STATIC ${UNITY_DIR}/unity.c)
target_include_directories(unity PUBLIC ${UNITY_DIR})

enable_testing()

# The other units that a unit calls
set(antenna_choice_NEEDS pick touch_policy)
set(choices_NEEDS antenna_choice band_choice frequency_entry pick touch_policy transverter_offset)
set(band_choice_NEEDS frequency_entry pick touch_policy transverter_offset)
set(frequency_entry_NEEDS transverter_offset)
set(filter_editor_NEEDS filter_commands filter_scale)
set(turned_filter_NEEDS filter_scale)
set(turned_text_NEEDS filter_scale)
set(listening_filter_NEEDS filter_commands filter_scale)

# One program for each test file: test_<unit>.cpp tests <unit>.cpp in main/radio
file(GLOB TESTS CONFIGURE_DEPENDS test_*.cpp)
foreach(test ${TESTS})
  get_filename_component(name ${test} NAME_WE)
  string(REPLACE test_ "" unit ${name})
  set(source ${MAIN}/radio/${unit}.cpp)
  if(NOT EXISTS ${source})
    set(source "")
  endif()
  foreach(needed ${${unit}_NEEDS})
    list(APPEND source ${MAIN}/radio/${needed}.cpp)
  endforeach()
  add_executable(${name} ${test} ${source})
  target_include_directories(${name} PRIVATE ${MAIN}/radio ${MAIN}/ui)  # ui: for the figures of the meters
  target_link_libraries(${name} PRIVATE unity)
  target_compile_options(${name} PRIVATE -fno-exceptions -Wall -Wextra -Werror)
  add_test(NAME ${name} COMMAND ${name})
endforeach()
