# Draws the real screens of the firmware on the PC and compares them with the design. See README.md.
cmake_minimum_required(VERSION 3.20)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "")
endif()
project(ui_sim C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_C_FLAGS_RELEASE "-O2")
set(CMAKE_CXX_FLAGS_RELEASE "-O2")

set(UI ${CMAKE_SOURCE_DIR}/../../main/ui)
set(LVGL_DIR ${CMAKE_SOURCE_DIR}/../../managed_components/lvgl__lvgl CACHE PATH "LVGL source, the version in dependencies.lock.esp32s3")

file(GLOB_RECURSE LVGL_SOURCES ${LVGL_DIR}/src/*.c)
add_library(lvgl STATIC ${LVGL_SOURCES})
target_include_directories(lvgl PUBLIC ${LVGL_DIR} ${LVGL_DIR}/include ${LVGL_DIR}/src ${CMAKE_SOURCE_DIR}/config)
# LV_INV_BUF_SIZE: as in the CMakeLists.txt of the firmware
target_compile_definitions(lvgl PUBLIC LV_INV_BUF_SIZE=64 LV_CONF_SKIP LV_CONF_KCONFIG_EXTERNAL_INCLUDE="sdkconfig.h" _CRT_SECURE_NO_WARNINGS)
target_compile_options(lvgl PRIVATE -w)

file(GLOB_RECURSE UI_SOURCES CONFIGURE_DEPENDS
  ${UI}/theme/*.cpp ${UI}/widgets/*.cpp ${UI}/main_screen/*.cpp ${UI}/settings/*.cpp)
file(GLOB STATES CONFIGURE_DEPENDS states/*.cpp)
file(GLOB TESTS CONFIGURE_DEPENDS tests/*.cpp)
enable_testing()

# The screen size is fixed when the UI is compiled, so there is one set of programs for each board
foreach(size 800x480 1280x720)
  file(GLOB FONTS ${UI}/theme/fonts/${size}/*.c)
  add_library(ui_${size} STATIC ${UI_SOURCES} ${STATES} sim/sim.c ${FONTS})
  # Of sound_scope only the header: the programs that call it have a stand-in of their own
  target_include_directories(ui_${size} PUBLIC ${UI} sim states ${CMAKE_SOURCE_DIR}/../../components/sound_scope/include)
  target_link_libraries(ui_${size} PUBLIC lvgl)
  if(size STREQUAL 1280x720)
    target_compile_definitions(ui_${size} PUBLIC CONFIG_IDF_TARGET_ESP32P4=1)
  endif()
  # The screens of the client of a radio unit are built here too. A menu only has them when it is asked to
  target_compile_definitions(ui_${size} PRIVATE CONFIG_RRC_CLIENT=1)
  target_compile_options(ui_${size} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti -Wall -Wextra -Werror>)
  foreach(test ${TESTS})
    get_filename_component(name ${test} NAME_WE)
    add_executable(${name}_${size} ${test})
    target_link_libraries(${name}_${size} PRIVATE ui_${size})
    target_compile_options(${name}_${size} PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra)
    if(NOT name STREQUAL render)
      add_test(NAME ${name}_${size} COMMAND ${name}_${size})
    endif()
  endforeach()
endforeach()

# The state behind the screens. It is the same for every screen size
set(MAIN ${CMAKE_SOURCE_DIR}/../../main)
file(GLOB RADIO_UNITS CONFIGURE_DEPENDS ${MAIN}/radio/*.cpp)
list(FILTER RADIO_UNITS EXCLUDE REGEX radio_subject_updater)
add_executable(radio_model model/radio_model.cpp ${UI}/radio_model.cpp ${RADIO_UNITS} sim/sim.c)
add_executable(radio_settings model/radio_settings.cpp ${UI}/radio_settings.cpp ${UI}/link_fault.cpp ${UI}/radio_model.cpp
  ${RADIO_UNITS} sim/sim.c)
add_executable(settings_storage model/settings_storage.cpp ${MAIN}/settings_storage.cpp)
add_executable(screensaver model/screensaver.cpp ${MAIN}/screensaver.cpp ${MAIN}/radio/radio_subjects.cpp sim/sim.c)
add_executable(antenna_control model/antenna_control.cpp ${MAIN}/antenna_control.cpp ${MAIN}/radio/radio_subjects.cpp)
add_executable(antenna_link model/antenna_link.cpp ${MAIN}/antenna_link.cpp ${MAIN}/radio/antenna_request.cpp)
target_compile_definitions(antenna_link PRIVATE CONFIG_ANTENNA_APP_HEARTBEAT_ENABLE CONFIG_ANTENNA_APP_HEARTBEAT_INTERVAL=30)
add_executable(cat_parser model/cat_parser.cpp ${MAIN}/cat_parser.cpp ${MAIN}/cat_state.cpp ${MAIN}/screensaver.cpp
  ${RADIO_UNITS} sim/sim.c)
foreach(name radio_model radio_settings settings_storage screensaver antenna_control antenna_link cat_parser)
  target_include_directories(${name} PRIVATE model/esp sim ${MAIN} ${UI})
  target_link_libraries(${name} PRIVATE lvgl)
  # As the firmware, which also uses the older functions for subjects
  target_compile_options(${name} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti -Wall -Wextra -Werror
    -Wno-deprecated-declarations -Wno-missing-field-initializers -Wno-missing-braces>)
  add_test(NAME ${name} COMMAND ${name})
endforeach()
# The log of the parser is left out, and with it what only the log reads
target_compile_options(cat_parser PRIVATE -Wno-unused-variable -Wno-unused-parameter -Wno-return-type-c-linkage)

# The messages of the antenna server, through the client of the firmware and its JSON library
set(CJSON ${CMAKE_SOURCE_DIR}/../../managed_components/espressif__cjson/cJSON)
add_executable(websocket_client model/websocket_client.cpp ${MAIN}/websocket_client.cpp ${CJSON}/cJSON.c)
target_include_directories(websocket_client PRIVATE model/esp ${MAIN} ${CJSON})
target_compile_definitions(websocket_client PRIVATE _CRT_SECURE_NO_WARNINGS CONFIG_ANTENNA_SERVER_HOSTNAME="server"
  CONFIG_ANTENNA_SERVER_PORT=80 CONFIG_ANTENNA_WS_URI="/ws" CONFIG_ANTENNA_RECONNECT_INTERVAL=5
  CONFIG_ANTENNA_ENABLE_MDNS_LOOKUP)
target_link_libraries(websocket_client PRIVATE lvgl)
# The firmware's own code is checked by its build
target_compile_options(websocket_client PRIVATE -w)
add_test(NAME websocket_client COMMAND websocket_client)

# The main screen on top of that state
set(MAIN_VIEW ${UI}/main_view.cpp ${UI}/main_view_parts.cpp ${UI}/main_view_values.cpp ${UI}/main_view_strip.cpp
  ${UI}/main_view_filter.cpp ${UI}/main_view_keys.cpp ${UI}/main_view_sound.cpp ${UI}/large_filter_data.cpp ${UI}/link_fault.cpp
  ${MAIN}/macro_library.cpp)
foreach(size 800x480 1280x720)
  foreach(name main_view main_view_strips main_view_choices main_view_filter main_view_knobs main_view_macros
      main_view_strip_knob)
    set(test ${name}_${size})
    add_executable(${test} model/${name}.cpp ${MAIN_VIEW} ${UI}/radio_model.cpp ${MAIN}/screensaver.cpp ${RADIO_UNITS})
    target_include_directories(${test} PRIVATE . model/esp tests ${MAIN})
    target_link_libraries(${test} PRIVATE ui_${size})
    target_compile_options(${test} PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra -Werror
      -Wno-deprecated-declarations -Wno-missing-field-initializers -Wno-missing-braces)
    add_test(NAME ${test} COMMAND ${test})
  endforeach()
endforeach()

# The picture of the received sound, MUTE with it and the listening filter, in a build with the client of a radio unit
foreach(size 800x480 1280x720)
  foreach(name main_view_sound main_view_mute main_view_listen)
    set(test ${name}_${size})
    add_executable(${test} model/${name}.cpp model/made_up_sound_scope.cpp ${MAIN_VIEW} ${UI}/radio_model.cpp
      ${MAIN}/screensaver.cpp ${RADIO_UNITS})
    target_compile_definitions(${test} PRIVATE CONFIG_RRC_CLIENT=1)
    target_include_directories(${test} PRIVATE . model/esp tests ${MAIN})
    target_link_libraries(${test} PRIVATE ui_${size})
    target_compile_options(${test} PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra -Werror
      -Wno-deprecated-declarations -Wno-missing-field-initializers -Wno-missing-braces -Wno-return-type-c-linkage)
    add_test(NAME ${test} COMMAND ${test})
  endforeach()
endforeach()

# Random messages, fingers and choices on the main screen, through the real parser. Another run: stress_<size> <seed> <steps>
foreach(size 800x480 1280x720)
  set(test stress_${size})
  add_executable(${test} model/stress.cpp model/made_up_sound_scope.cpp ${MAIN_VIEW} ${UI}/radio_model.cpp
    ${MAIN}/screensaver.cpp ${MAIN}/cat_parser.cpp ${MAIN}/cat_state.cpp ${RADIO_UNITS})
  target_compile_definitions(${test} PRIVATE CONFIG_RRC_CLIENT=1 WITH_CAT_PARSER)
  target_include_directories(${test} PRIVATE . model/esp tests ${MAIN})
  target_link_libraries(${test} PRIVATE ui_${size})
  target_compile_options(${test} PRIVATE -w)
  foreach(seed 1 2 3)
    add_test(NAME ${test}_${seed} COMMAND ${test} ${seed} 20000)
  endforeach()
endforeach()

# A video of the features, played on the real UI: see demo/make_feature_video.py. sound_scope.cpp is built as it is,
# with stand-ins for the board in demo/esp
set(SOUND ${CMAKE_SOURCE_DIR}/../../components/sound_scope)
set(CLIENT ${CMAKE_SOURCE_DIR}/../../components/rrc_client)
set(BOARD_AUDIO ${CMAKE_SOURCE_DIR}/../../components/board_audio/include)
add_library(feature_board OBJECT EXCLUDE_FROM_ALL demo/waterfall_board.cpp ${SOUND}/sound_scope.cpp
  ${SOUND}/scope_view.cpp ${SOUND}/spectrum.cpp)
target_include_directories(feature_board PRIVATE demo demo/esp model/esp config ${SOUND} ${SOUND}/include ${CLIENT}
  ${CLIENT}/include ${BOARD_AUDIO} ${CMAKE_SOURCE_DIR}/../sound_scope)
target_compile_options(feature_board PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra)
add_executable(feature_demo EXCLUDE_FROM_ALL demo/feature_demo.cpp
  ${MAIN}/remote/remote_view.cpp ${MAIN}/remote/remote_cw.cpp)
# The settings with all that they change. That list is set further down: a deferred call reads it then
cmake_language(DEFER CALL target_sources feature_demo PRIVATE ${SETTINGS_VIEW})
target_compile_definitions(feature_demo PRIVATE CONFIG_RRC_CLIENT=1)
target_include_directories(feature_demo PRIVATE . demo model model/esp tests ${MAIN} ${CLIENT} ${BOARD_AUDIO})
target_link_libraries(feature_demo PRIVATE feature_board ui_1280x720)
target_compile_options(feature_demo PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra
  -Wno-deprecated-declarations -Wno-missing-field-initializers -Wno-missing-braces -Wno-return-type-c-linkage)

# The large filter on top of its rules: what it draws, and fingers on it
foreach(size 800x480 1280x720)
  foreach(name large_filter large_filter_touch)
    add_executable(${name}_${size} model/${name}.cpp ${UI}/large_filter_data.cpp
      ${MAIN}/radio/filter_scale.cpp ${MAIN}/radio/filter_editor.cpp ${MAIN}/radio/filter_commands.cpp)
    target_include_directories(${name}_${size} PRIVATE . tests ${MAIN})
    target_link_libraries(${name}_${size} PRIVATE ui_${size})
    target_compile_options(${name}_${size} PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra -Werror
      -Wno-missing-field-initializers -Wno-unused-function)
    add_test(NAME ${name}_${size} COMMAND ${name}_${size})
  endforeach()
endforeach()

# The macros page on top of the macros as they are kept
foreach(size 800x480 1280x720)
  add_executable(macros_page_${size} model/macros_page.cpp ${MAIN}/radio/macro_store.cpp)
  target_include_directories(macros_page_${size} PRIVATE tests ${MAIN})
  target_link_libraries(macros_page_${size} PRIVATE ui_${size})
  target_compile_options(macros_page_${size} PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra -Werror)
  add_test(NAME macros_page_${size} COMMAND macros_page_${size})
endforeach()

# The settings with all that they change, from the start of the UI on
set(SETTINGS_VIEW model/made_up_device.cpp ${UI}/ui.cpp ${UI}/filter_choice.cpp ${UI}/settings_view.cpp
  ${UI}/settings_view_values.cpp ${UI}/settings_view_changes.cpp ${UI}/radio_settings.cpp ${MAIN_VIEW} ${UI}/radio_model.cpp
  ${MAIN}/settings_boot.cpp ${MAIN}/screensaver.cpp ${RADIO_UNITS})
foreach(size 800x480 1280x720)
  add_executable(settings_view_${size} model/settings_view.cpp ${SETTINGS_VIEW})
  # The same in a build with the client of a radio unit, on top of a made-up one
  add_executable(remote_view_${size} model/remote_view.cpp model/made_up_sound_scope.cpp ${SETTINGS_VIEW}
    ${MAIN}/remote/remote_view.cpp ${MAIN}/remote/remote_cw.cpp)
  target_compile_definitions(remote_view_${size} PRIVATE CONFIG_RRC_CLIENT=1)
  foreach(name settings_view remote_view)
    target_include_directories(${name}_${size} PRIVATE model model/esp tests ${MAIN})
    target_link_libraries(${name}_${size} PRIVATE ui_${size})
    target_compile_options(${name}_${size} PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra -Werror
      -Wno-deprecated-declarations -Wno-missing-field-initializers -Wno-missing-braces -Wno-return-type-c-linkage)
    add_test(NAME ${name}_${size} COMMAND ${name}_${size})
  endforeach()
endforeach()
