# ES8311 codec and speaker amplifier of the Waveshare ESP32-P4-WIFI6. For other chips this component is empty.
if(NOT IDF_TARGET STREQUAL "esp32p4")
    idf_component_register()
    return()
endif()

idf_component_register(SRCS "board_audio.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_driver_i2c esp_driver_i2s espressif__esp_codec_dev
                       PRIV_REQUIRES esp_driver_gpio)
