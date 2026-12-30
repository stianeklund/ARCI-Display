# Runs the logic of components/rrc_client on the PC, without ESP-IDF:
#   cmake -G Ninja -S test/rrc_client -B <build folder> -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
#   ninja -C <build folder> && ctest -j 8 --test-dir <build folder> --output-on-failure
# Unity comes with ESP-IDF: set IDF_PATH, or give -DUNITY_DIR=<folder with unity.c>.
# The keyer test and the client tests build OpenRRC from the submodule.
cmake_minimum_required(VERSION 3.20)
project(rrc_client_tests C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_C_STANDARD 17)
# The client tests simulate hours. CMake's own default may be a debug build (clang on Windows): optimised all the same,
# with the assertions and the library's checks left in
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  add_compile_options(-O2)
endif()

set(COMPONENTS_DIR ${CMAKE_SOURCE_DIR}/../../components)
set(UNIT_DIR ${COMPONENTS_DIR}/rrc_client)
set(OPENRRC_DIR ${COMPONENTS_DIR}/openrrc_core/openrrc)
set(OPENRRC_SRC ${OPENRRC_DIR}/src)
set(UNITY_DIR $ENV{IDF_PATH}/components/unity/unity/src CACHE PATH "Folder with unity.c")
add_library(unity STATIC ${UNITY_DIR}/unity.c)
target_include_directories(unity PUBLIC ${UNITY_DIR})
target_compile_definitions(unity PUBLIC UNITY_INCLUDE_DOUBLE)

add_library(openrrc_keyer STATIC ${OPENRRC_SRC}/keyer/cw_keyer.c ${OPENRRC_SRC}/util/fmt.c)
target_include_directories(openrrc_keyer PUBLIC ${OPENRRC_SRC})

# The whole program, for the radio unit of the client tests
file(STRINGS ${OPENRRC_SRC}/port/lpc2387/core_sources.txt OPENRRC_CORE REGEX "^src/")
list(TRANSFORM OPENRRC_CORE PREPEND "${OPENRRC_DIR}/")
add_library(openrrc STATIC ${OPENRRC_CORE})
target_include_directories(openrrc PUBLIC ${OPENRRC_SRC})
target_compile_options(openrrc PRIVATE -w)
target_compile_definitions(openrrc PRIVATE _CRT_SECURE_NO_WARNINGS)

set(TEST_WARNINGS -fno-exceptions -fno-rtti -Wall -Wextra -Werror)

# The client core as the firmware has it, with the radio unit and the network around it
add_library(client_rig STATIC
  ${UNIT_DIR}/session.cpp ${UNIT_DIR}/call.cpp ${UNIT_DIR}/radio_link.cpp ${UNIT_DIR}/voice.cpp ${UNIT_DIR}/keyer.cpp
  ${UNIT_DIR}/listen_filter.cpp
  ${UNIT_DIR}/mute_memory.cpp ${UNIT_DIR}/stream_meter.cpp ${UNIT_DIR}/cat_guard.cpp ${UNIT_DIR}/rate_converter.cpp
  ${UNIT_DIR}/cw_sequence.cpp ${UNIT_DIR}/settings_model.cpp
  ${UNIT_DIR}/settings_codec.cpp ${UNIT_DIR}/settings_book.cpp client_rig.cpp sim_network.cpp radio_unit.c)
target_include_directories(client_rig PUBLIC ${CMAKE_SOURCE_DIR} ${UNIT_DIR} ${UNIT_DIR}/include
  ${COMPONENTS_DIR}/board_audio/include)
target_link_libraries(client_rig PUBLIC openrrc unity)
target_compile_options(client_rig PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${TEST_WARNINGS}> -Wall -Wextra -Werror)
target_compile_definitions(client_rig PRIVATE _CRT_SECURE_NO_WARNINGS)

enable_testing()

# One program for each test file: test_<unit>.cpp tests <unit> in components/rrc_client, test_client_<what>.cpp the
# client as a whole
file(GLOB TESTS CONFIGURE_DEPENDS test_*.cpp)
foreach(test ${TESTS})
  get_filename_component(name ${test} NAME_WE)
  string(SUBSTRING ${name} 5 -1 unit)
  add_executable(${name} ${test} no_error_windows.cpp)  # A source, not a library: nothing refers to it
  if(unit MATCHES "^client_")
    target_link_libraries(${name} PRIVATE client_rig)
  elseif(EXISTS ${UNIT_DIR}/${unit}.cpp)  # Some units are a header only
    target_sources(${name} PRIVATE ${UNIT_DIR}/${unit}.cpp)
  endif()
  target_include_directories(${name} PRIVATE ${UNIT_DIR} ${UNIT_DIR}/include ${COMPONENTS_DIR}/board_audio/include)
  target_link_libraries(${name} PRIVATE unity)
  target_compile_options(${name} PRIVATE ${TEST_WARNINGS})
  target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES TIMEOUT 120)
endforeach()
target_link_libraries(test_keyer PRIVATE openrrc_keyer)
target_sources(test_settings_codec PRIVATE ${UNIT_DIR}/settings_model.cpp)
target_sources(test_settings_book PRIVATE ${UNIT_DIR}/settings_codec.cpp ${UNIT_DIR}/settings_model.cpp)
target_sources(test_keyer_runner PRIVATE ${UNIT_DIR}/keyer.cpp)
target_link_libraries(test_keyer_runner PRIVATE openrrc_keyer)
