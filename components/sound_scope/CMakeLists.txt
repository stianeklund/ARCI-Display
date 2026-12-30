# The sound of the radio as a picture on the ESP32-P4 display with the OpenRRC client. For all else only the header.
# CONFIG_ options choose source files only. The requirements must not depend on them.
if(NOT IDF_TARGET STREQUAL "esp32p4")
    idf_component_register(INCLUDE_DIRS "include" REQUIRES esp_lcd)
    return()
endif()

set(SRCS)
if(CONFIG_RRC_CLIENT)
    list(APPEND SRCS "sound_scope.cpp" "scope_view.cpp" "spectrum.cpp")
    if(CONFIG_SOUND_SCOPE_LOG)
        list(APPEND SRCS "scope_log.cpp")
    endif()
endif()

idf_component_register(SRCS ${SRCS}
                       INCLUDE_DIRS "include"
                       REQUIRES esp_lcd
                       PRIV_REQUIRES rrc_client espressif__dl_fft esp_driver_ppa esp_timer heap log)
