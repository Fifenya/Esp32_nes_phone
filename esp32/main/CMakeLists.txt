idf_component_register(SRCS "main.c" "lcd.c" "gfx.c" "ui.c" "rom.c" "input.c" "web.c"
                       INCLUDE_DIRS "."
                       REQUIRES driver esp_wifi esp_http_server esp_timer nvs_flash spiffs
                       EMBED_TXTFILES "index.html")
