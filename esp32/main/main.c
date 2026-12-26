#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "board.h"
#include "buttons.h"
#include "esp_spiffs.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game.h"
#include "input.h"
#include "lcd.h"
#include "nvs_flash.h"
#include "speaker.h"
#include "ui.h"
#include "web.h"

static ui_t ui = {.bgr = true, .speaker = SPEAKER_DEFAULT};   // дисплей: порядок BGR

static void draw_ui(const void *ctx, canvas_t *c) { ui_draw(ctx, c); }

static void draw_boot(const void *ctx, canvas_t *c)
{
    gfx_fill(c, 0, 0, SCREEN_W, SCREEN_H, RGB(0, 0, 0));
    gfx_text(c, (SCREEN_W - 18 * (int)strlen(CONSOLE_NAME)) / 2, 90, CONSOLE_NAME, RGB(255, 216, 0), 3, 9);
    gfx_text(c, 58, 140, ctx, RGB(255, 255, 255), 2, 24);
}

static int by_name(const void *a, const void *b) { return strcasecmp(a, b); }

static void scan_games(void)
{
    ui.count = 0;
    DIR *d = opendir(STORAGE);
    if (d) {
        struct dirent *e;
        while (ui.count < UI_MAX_GAMES && (e = readdir(d)))
            if (rom_supported_name(e->d_name) && strlen(e->d_name) < ROM_NAME_MAX)
                strcpy(ui.games[ui.count++], e->d_name);
        closedir(d);
    }
    qsort(ui.games, ui.count, ROM_NAME_MAX, by_name);
    ui.screen = UI_LIST;
    ui_clamp(&ui);
}

// настройки переживают выключение
static void settings(bool save)
{
    nvs_handle_t h;
    if (nvs_open("console", NVS_READWRITE, &h) != ESP_OK) return;
    uint8_t speaker = ui.speaker, bgr = ui.bgr;
    if (save) {
        nvs_set_u8(h, "speaker", speaker);
        nvs_set_u8(h, "bgr", bgr);
        nvs_commit(h);
    } else {
        if (nvs_get_u8(h, "speaker", &speaker) == ESP_OK) ui.speaker = speaker;
        if (nvs_get_u8(h, "bgr", &bgr) == ESP_OK) ui.bgr = bgr;
    }
    nvs_close(h);
}

static void load_info(void)
{
    char path[80];
    uint8_t head[16];
    size_t len = 0;
    struct stat st = {0};
    snprintf(path, sizeof(path), STORAGE "/%s", ui.games[ui.cursor]);
    stat(path, &st);
    FILE *f = fopen(path, "rb");
    if (f) {
        len = fread(head, 1, sizeof(head), f);
        fclose(f);
    }
    rom_parse(ui.games[ui.cursor], head, len, (unsigned)st.st_size, &ui.info);
}

static void open_game(void)
{
    load_info();
    ui.message[0] = 0;
    const char *f = ui.info.format;
    if (!strncmp(f, "INES", 4) || !strncmp(f, "NES", 3) ||
        !strcmp(f, "MASTER SYSTEM") || !strcmp(f, "SG-1000") || !strcmp(f, "GAME GEAR")) {
        input_set_game(true);
        bool ran = game_run(ui.games[ui.cursor], ui.speaker, ui.message, sizeof(ui.message));
        input_set_game(false);
        if (ran) return;
    } else {
        snprintf(ui.message, sizeof(ui.message), "This format is not supported yet");
    }
    ui.screen = UI_INFO;
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    settings(false);
    speaker_init();
    buttons_init();

    lcd_init();
    lcd_set_bgr(ui.bgr);
    lcd_render(draw_boot, "STARTING...");   // первый запуск форматирует память
    esp_vfs_spiffs_conf_t fs = {
        .base_path = STORAGE, .partition_label = "storage",
        .max_files = 4, .format_if_mount_failed = true,
    };
    ESP_ERROR_CHECK(esp_vfs_spiffs_register(&fs));
    web_start();

    uint8_t prev = 0;
    int repeat = 0;
    bool dirty = true;
    for (;;) {
        if (atomic_exchange(&web_files_changed, false)) {
            scan_games();
            dirty = true;
        }
        switch (input_command()) {
        case CMD_REBOOT:
        case CMD_RESET: esp_restart();          // в меню «сброс» перезагружает приставку
        case CMD_MENU: ui.screen = UI_LIST; dirty = true; break;
        default: break;
        }
        uint8_t now = input_get();
        uint8_t pressed = now & ~prev;
        // автоповтор прокрутки при удержании
        if (now == prev && (now & (BTN_UP | BTN_DOWN))) {
            if (++repeat > 20 && repeat % 5 == 0) pressed = now & (BTN_UP | BTN_DOWN);
        } else repeat = 0;
        prev = now;
        if (pressed) {
            bool speaker = ui.speaker, bgr = ui.bgr;
            if (ui_input(&ui, pressed)) {
                open_game();
                prev = 0;
            }
            if (bgr != ui.bgr) lcd_set_bgr(ui.bgr);
            if (speaker != ui.speaker || bgr != ui.bgr) settings(true);
            dirty = true;
        }
        if (dirty) {
            lcd_render(draw_ui, &ui);
            dirty = false;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
