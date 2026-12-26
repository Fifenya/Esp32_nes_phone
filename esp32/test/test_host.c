// Проверка на компьютере: разбор ROM, логика меню и снимки экрана (PPM)
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "input.h"
#include "keys.h"
#include "ui.h"

static void shot(const ui_t *u, const char *path)
{
    static uint16_t px[SCREEN_W * 16];
    FILE *f = fopen(path, "wb");
    assert(f);
    fprintf(f, "P6 %d %d 255\n", SCREEN_W, SCREEN_H);
    for (int y = 0; y < SCREEN_H; y += 16) {
        canvas_t c = {px, y, 16};
        ui_draw(u, &c);
        for (int i = 0; i < SCREEN_W * 16; i++) {
            uint16_t v = (uint16_t)(px[i] >> 8 | px[i] << 8);
            unsigned char rgb[3] = {(v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3};
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
}

static void test_keys(void)
{
    keys_t k = {0};
    assert(keys_step(&k, 1, 100) == KEYS_NONE && k.state == 1);     // нажатие сразу
    keys_step(&k, 0, 105);
    assert(k.state == 1);                                           // дребезг
    keys_step(&k, 0, 120);
    assert(k.state == 0);
    assert(keys_step(&k, KEY_MENU, 200) == KEYS_NONE);
    assert(keys_step(&k, 0, 400) == KEYS_MENU);                     // короткое нажатие
    assert(keys_step(&k, KEY_MENU, 1000) == KEYS_NONE);
    assert(keys_step(&k, KEY_MENU, 2499) == KEYS_NONE);
    assert(keys_step(&k, KEY_MENU, 2500) == KEYS_REBOOT);
    assert(keys_step(&k, KEY_MENU, 3000) == KEYS_NONE);             // один раз
    assert(keys_step(&k, 0, 3100) == KEYS_NONE);                    // отпускание не открывает меню
    keys_t t = {0};
    keys_step(&t, KEY_L | KEY_R, 100);
    assert(keys_buttons(&t, false, 100) == (BTN_LEFT | BTN_RIGHT));   // меню: страницы
    assert(keys_buttons(&t, true, 0) == (BTN_A | BTN_B));             // игра: турбо
    assert(keys_buttons(&t, true, KEYS_TURBO_MS) == 0);
}

int main(int argc, char **argv)
{
    test_keys();
    (void)argv;
    char n[ROM_NAME_MAX];
    assert(rom_clean_name("Game (U).nes", n) && !strcmp(n, "Game (U).nes"));
    assert(rom_clean_name("../../x.nes", n) && !strchr(n, '/'));
    assert(rom_clean_name("Танчики.NES", n) && !strcmp(n, "_.NES"));
    assert(!rom_clean_name("virus.exe", n));
    char longname[300];
    memset(longname, 'a', 250);
    strcpy(longname + 250, ".sms");
    assert(rom_clean_name(longname, n) && strlen(n) == ROM_NAME_MAX - 1);

    rom_info_t r;
    uint8_t h[16] = {'N', 'E', 'S', 0x1a, 2, 1, 0x40};
    rom_parse("a.nes", h, 16, 40976, &r);
    assert(r.mapper == 4 && r.prg_kb == 32 && r.chr_kb == 8 && !strcmp(r.format, "INES"));
    h[7] = 0x08; h[8] = 1;
    rom_parse("a.nes", h, 16, 40976, &r);
    assert(r.mapper == 260 && !strcmp(r.format, "NES 2.0"));
    assert(rom_supported_name("Sonic.GEN") && rom_supported_name("x.md"));
    rom_parse("a.nes", h, 3, 3, &r);
    assert(r.mapper == -1);

    static ui_t u;
    static const char *demo[] = {"Alpha Quest.nes", "Brick Tower.nes", "Comet Run.sms"};
    for (u.count = 0; u.count < 3; u.count++) strcpy(u.games[u.count], demo[u.count]);
    ui_input(&u, BTN_UP);
    assert(u.cursor == 5);
    ui_input(&u, BTN_DOWN);
    assert(u.cursor == 0);
    ui_input(&u, BTN_DOWN);
    if (argc > 1) shot(&u, "list.ppm");
    assert(ui_input(&u, BTN_A) && u.screen == UI_LIST);
    u.screen = UI_INFO;
    u.info = (rom_info_t){"INES", 5, 128, 128, 262160};
    strcpy(u.message, "Mapper 5 not supported");
    if (argc > 1) shot(&u, "info.ppm");
    ui_input(&u, BTN_B);
    u.cursor = u.count;
    ui_input(&u, BTN_A);
    assert(u.screen == UI_COLORS);
    if (argc > 1) shot(&u, "colors.ppm");

    u.screen = UI_LIST;
    u.count = UI_MAX_GAMES;
    u.cursor = 0;
    for (int i = 0; i < 40; i++) ui_input(&u, BTN_RIGHT);
    assert(u.cursor == UI_MAX_GAMES + 2 && u.top == UI_MAX_GAMES + UI_EXTRA - UI_ROWS);
    ui_input(&u, BTN_A);
    assert(u.bgr);
    ui_input(&u, BTN_UP);
    ui_input(&u, BTN_A);
    assert(u.speaker);
    puts("OK");
    return 0;
}
