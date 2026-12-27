# OpenRRC's protocol files, unchanged, from the submodule in openrrc/. Corrections go into OpenRRC, not here.
# Only the ESP32-P4 display gets the client. For other chips this component is empty.
if(NOT IDF_TARGET STREQUAL "esp32p4")
    idf_component_register()
    return()
endif()

set(OPENRRC_SRC "${CMAKE_CURRENT_LIST_DIR}/openrrc/src")
if(NOT EXISTS "${OPENRRC_SRC}/rtp/rtp.c")
    message(FATAL_ERROR "OpenRRC is missing. Run: git submodule update --init")
endif()

# radio_modes.c refers to the modes of all radios, so modes_a to modes_c are needed too
set(OPENRRC_FILES
    app/scheduler
    util/fmt util/fw_atoi util/ipv4 util/log_line util/md5
    sip/call_history sip/sip_build sip/sip_digest sip/sip_parse sip/sip_prepare
    sip/sip_session sip/sip_tables sip/sip_text sip/sip_transport
    rtp/rtp
    audio/adpcm audio/audio_coding audio/audio_dsp audio/audio_mixer audio/tone_voice
    radio/modes_a radio/modes_b radio/modes_c radio/modes_d radio/peer_announce
    radio/program_modes radio/radio_modes radio/radioctrl radio/rtp_ptt_off
    keyer/cw_keyer winkeyer/winkeyer io/ptt_marker
)
list(TRANSFORM OPENRRC_FILES PREPEND "${OPENRRC_SRC}/")
list(TRANSFORM OPENRRC_FILES APPEND ".c")

idf_component_register(SRCS ${OPENRRC_FILES} INCLUDE_DIRS "${OPENRRC_SRC}")

# Its tags have a fixed length and no closing zero, on purpose. GCC 15 warns about that, and ESP-IDF makes it an error
set_source_files_properties("${OPENRRC_SRC}/util/log_line.c" PROPERTIES
    COMPILE_OPTIONS "-Wno-unterminated-string-initialization")
