# Runs the logic of the USB sound card test on the PC, without ESP-IDF:
#   cmake -G Ninja -S test/usb_audio -B <build folder> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
#   ninja -C <build folder> && ctest -j 8 --test-dir <build folder> --output-on-failure
# Unity comes with ESP-IDF: set IDF_PATH, or give -DUNITY_DIR=<folder with unity.c>.
cmake_minimum_required(VERSION 3.20)
project(usb_audio_tests C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_C_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

set(COMPONENTS_DIR ${CMAKE_SOURCE_DIR}/../../components)
set(UNITY_DIR $ENV{IDF_PATH}/components/unity/unity/src CACHE PATH "Folder with unity.c")
add_library(unity STATIC ${UNITY_DIR}/unity.c)
target_include_directories(unity PUBLIC ${UNITY_DIR})

enable_testing()
file(GLOB TESTS CONFIGURE_DEPENDS test_*.cpp)
foreach(test ${TESTS})
  get_filename_component(name ${test} NAME_WE)
  add_executable(${name} ${test} ${CMAKE_SOURCE_DIR}/../rrc_client/no_error_windows.cpp)
  target_include_directories(${name} PRIVATE ${COMPONENTS_DIR}/usb_audio ${COMPONENTS_DIR}/board_audio/include
    ${CMAKE_SOURCE_DIR}/../usb_audio_board/main)
  target_link_libraries(${name} PRIVATE unity)
  target_compile_options(${name} PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra -Werror)
  target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES TIMEOUT 120)
endforeach()
