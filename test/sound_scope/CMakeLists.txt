# Runs the portable part of components/sound_scope on the PC, without ESP-IDF:
#   cmake -G Ninja -S test/sound_scope -B <build folder> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
#   ninja -C <build folder> && ctest --test-dir <build folder> --output-on-failure
# Unity comes with ESP-IDF: set IDF_PATH, or give -DUNITY_DIR=<folder with unity.c>.
# To look at the picture, run test_scope_view <folder>: it writes a few .ppm files there.
cmake_minimum_required(VERSION 3.20)
project(sound_scope_tests C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_C_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

set(UNIT_DIR ${CMAKE_SOURCE_DIR}/../../components/sound_scope)
set(UNITY_DIR $ENV{IDF_PATH}/components/unity/unity/src CACHE PATH "Folder with unity.c")
add_library(unity STATIC ${UNITY_DIR}/unity.c)
target_include_directories(unity PUBLIC ${UNITY_DIR})
target_compile_definitions(unity PUBLIC UNITY_INCLUDE_DOUBLE)

enable_testing()

add_executable(test_scope_view test_scope_view.cpp ${UNIT_DIR}/scope_view.cpp ${UNIT_DIR}/spectrum.cpp
  ${CMAKE_SOURCE_DIR}/../rrc_client/no_error_windows.cpp)
target_include_directories(test_scope_view PRIVATE ${UNIT_DIR} ${UNIT_DIR}/include ${UNIT_DIR}/../rrc_client/include)
target_link_libraries(test_scope_view PRIVATE unity)
target_compile_options(test_scope_view PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra -Werror)
target_compile_definitions(test_scope_view PRIVATE _CRT_SECURE_NO_WARNINGS)
add_test(NAME test_scope_view COMMAND test_scope_view)
set_tests_properties(test_scope_view PROPERTIES TIMEOUT 600)

add_executable(test_spectrum test_spectrum.cpp ${UNIT_DIR}/spectrum.cpp ${CMAKE_SOURCE_DIR}/../rrc_client/no_error_windows.cpp)
target_include_directories(test_spectrum PRIVATE ${UNIT_DIR} ${UNIT_DIR}/include ${UNIT_DIR}/../rrc_client/include)
target_link_libraries(test_spectrum PRIVATE unity)
target_compile_options(test_spectrum PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra -Werror)
add_test(NAME test_spectrum COMMAND test_spectrum)
set_tests_properties(test_spectrum PROPERTIES TIMEOUT 300)
