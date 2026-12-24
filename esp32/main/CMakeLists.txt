idf_component_register(SRCS "main.c" "lcd.c" "gfx.c" "ui.c" "rom.c" "input.c" "web.c" "game.c" "emu.cpp" "speaker.c" "buttons.c"
                       INCLUDE_DIRS "."
                       REQUIRES driver esp_driver_dac esp_wifi esp_http_server esp_timer nvs_flash spiffs esp_partition
                       LDFRAGMENTS "linker.lf"
                       EMBED_TXTFILES "index.html")
set_source_files_properties(emu.cpp PROPERTIES COMPILE_OPTIONS "-O3;-Wno-error")
