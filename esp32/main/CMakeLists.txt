if(IDF_TARGET STREQUAL "esp32s3")
    set(speaker speaker_i2s.c)     # у S3 нет ЦАП
    set(audio esp_driver_i2s)
    set(genesis gen.c)              # Mega Drive: нужна PSRAM
    set(genesis_lib gwenesis)
else()
    set(speaker speaker.c)
    set(audio esp_driver_dac)
endif()
idf_component_register(SRCS "main.c" "lcd.c" "gfx.c" "ui.c" "rom.c" "input.c" "web.c" "game.c" "emu.cpp" ${speaker} "buttons.c" ${genesis}
                       INCLUDE_DIRS "."
                       REQUIRES driver ${audio} esp_wifi esp_http_server esp_timer nvs_flash spiffs esp_partition ${genesis_lib}
                       LDFRAGMENTS "linker.lf"
                       EMBED_TXTFILES "index.html")
set_source_files_properties(emu.cpp PROPERTIES COMPILE_OPTIONS "-O3;-Wno-error")
