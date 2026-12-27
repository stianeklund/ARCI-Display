# Runs the logic of components/rrc_client on the PC, without ESP-IDF:
#   cmake -G Ninja -S test/rrc_client -B <build folder> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
#   ninja -C <build folder> && ctest --test-dir <build folder> --output-on-failure
# Unity comes with ESP-IDF: set IDF_PATH, or give -DUNITY_DIR=<folder with unity.c>.
# The keyer test builds OpenRRC's keyer from the submodule.
cmake_minimum_required(VERSION 3.20)
project(rrc_client_tests C CXX)
set(CMAKE_CXX_STANDARD 20)

set(COMPONENTS_DIR ${CMAKE_SOURCE_DIR}/../../components)
set(UNIT_DIR ${COMPONENTS_DIR}/rrc_client)
set(OPENRRC_SRC ${COMPONENTS_DIR}/openrrc_core/openrrc/src)
set(UNITY_DIR $ENV{IDF_PATH}/components/unity/unity/src CACHE PATH "Folder with unity.c")
add_library(unity STATIC ${UNITY_DIR}/unity.c)
target_include_directories(unity PUBLIC ${UNITY_DIR})

add_library(openrrc_keyer STATIC ${OPENRRC_SRC}/keyer/cw_keyer.c ${OPENRRC_SRC}/util/fmt.c)
target_include_directories(openrrc_keyer PUBLIC ${OPENRRC_SRC})

enable_testing()

# One program for each test file: test_<unit>.cpp tests <unit> in components/rrc_client
file(GLOB TESTS CONFIGURE_DEPENDS test_*.cpp)
foreach(test ${TESTS})
  get_filename_component(name ${test} NAME_WE)
  string(SUBSTRING ${name} 5 -1 unit)
  add_executable(${name} ${test})
  if(EXISTS ${UNIT_DIR}/${unit}.cpp)  # Some units are a header only
    target_sources(${name} PRIVATE ${UNIT_DIR}/${unit}.cpp)
  endif()
  target_include_directories(${name} PRIVATE ${UNIT_DIR} ${COMPONENTS_DIR}/board_audio/include)
  target_link_libraries(${name} PRIVATE unity)
  target_compile_options(${name} PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra -Werror)
  add_test(NAME ${name} COMMAND ${name})
endforeach()
target_link_libraries(test_keyer PRIVATE openrrc_keyer)
target_sources(test_keyer_runner PRIVATE ${UNIT_DIR}/keyer.cpp)
target_link_libraries(test_keyer_runner PRIVATE openrrc_keyer)
