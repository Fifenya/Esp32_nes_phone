#include "ui.h"
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "input.h"

#define BG      RGB(8, 8, 48)
#define BAR     RGB(200, 32, 40)
#define WHITE   RGB(255, 255, 255)
#define YELLOW  RGB(255, 216, 0)
#define CYAN    RGB(64, 224, 255)
#define GREY    RGB(150, 150, 180)
#define SEL     RGB(32, 56, 168)

void ui_clamp(ui_t *u)
{
    int items = u->count + 1;
    if (u->cursor >= items) u->cursor = items - 1;
    if (u->cursor < 0) u->cursor = 0;
    if (u->cursor < u->top) u->top = u->cursor;
    if (u->cursor >= u->top + UI_ROWS) u->top = u->cursor - UI_ROWS + 1;
    if (u->top > items - UI_ROWS) u->top = items - UI_ROWS;
    if (u->top < 0) u->top = 0;
}

bool ui_input(ui_t *u, uint8_t pressed)
{
    if (u->screen != UI_LIST) {
        if (pressed & BTN_B) u->screen = UI_LIST;
        return false;
    }
    int items = u->count + 1;
    if (pressed & BTN_UP)    u->cursor = (u->cursor + items - 1) % items;
    if (pressed & (BTN_DOWN | BTN_SELECT)) u->cursor = (u->cursor + 1) % items;
    if (pressed & BTN_LEFT)  u->cursor -= UI_ROWS;
    if (pressed & BTN_RIGHT) u->cursor += UI_ROWS;
    ui_clamp(u);
    if (pressed & (BTN_A | BTN_START)) {
        if (u->cursor == u->count) u->screen = UI_COLORS;
        else { u->screen = UI_INFO; return true; }
    }
    return false;
}

static void draw_list(const ui_t *u, canvas_t *c)
{
    char num[16];
    for (int row = 0; row < UI_ROWS && u->top + row < u->count + 1; row++) {
        int i = u->top + row, y = 40 + row * 19;
        bool sel = i == u->cursor, test = i == u->count;
        if (sel) {
            gfx_fill(c, 8, y - 3, 304, 19, SEL);
            gfx_text(c, 12, y, ">", YELLOW, 2, 1);
        }
        snprintf(num, sizeof(num), "%03d.", i + 1);
        gfx_text(c, 28, y, num, sel ? YELLOW : CYAN, 2, 4);
        char name[ROM_NAME_MAX];
        snprintf(name, sizeof(name), "%s", test ? "COLOR TEST" : u->games[i]);
        char *dot = test ? NULL : strrchr(name, '.');
        if (dot) *dot = 0;
        gfx_text(c, 82, y, name, sel ? YELLOW : WHITE, 2, 19);
    }
    if (!u->count) {
        gfx_text(c, 28, 80, "NO GAMES YET.", GREY, 2, 24);
        gfx_text(c, 28, 100, "UPLOAD A ROM FROM THE", GREY, 2, 24);
        gfx_text(c, 28, 120, "WEB PAGE.", GREY, 2, 24);
    }
}

static void draw_info(const ui_t *u, canvas_t *c)
{
    char s[48];
    gfx_text(c, 16, 48, u->games[u->cursor], YELLOW, 2, 24);
    snprintf(s, sizeof(s), "FORMAT: %s", u->info.format);
    gfx_text(c, 16, 80, s, WHITE, 2, 24);
    snprintf(s, sizeof(s), "SIZE: %u KB", (u->info.size + 1023) / 1024);
    gfx_text(c, 16, 102, s, WHITE, 2, 24);
    if (u->info.mapper >= 0) {
        snprintf(s, sizeof(s), "MAPPER: %d", u->info.mapper);
        gfx_text(c, 16, 124, s, WHITE, 2, 24);
        snprintf(s, sizeof(s), "PRG %u KB  CHR %u KB", u->info.prg_kb, u->info.chr_kb);
        gfx_text(c, 16, 146, s, WHITE, 2, 24);
    }
    gfx_text(c, 16, 180, "EMULATOR: NEXT STAGE", GREY, 2, 24);
}

static void draw_colors(canvas_t *c)
{
    static const char *names[] = {"RED", "GREEN", "BLUE", "WHITE"};
    for (int i = 0; i < 4; i++) {
        int y = 40 + i * 42;
        gfx_text(c, 8, y + 12, names[i], WHITE, 2, 5);
        for (int step = 0; step < 16; step++) {
            int v = step * 17;
            uint16_t col = i == 0 ? RGB(v, 0, 0) : i == 1 ? RGB(0, v, 0) : i == 2 ? RGB(0, 0, v) : RGB(v, v, v);
            gfx_fill(c, 80 + step * 14, y, 14, 34, col);
        }
    }
}

void ui_draw(const ui_t *u, canvas_t *c)
{
    gfx_fill(c, 0, 0, SCREEN_W, SCREEN_H, BG);
    gfx_fill(c, 0, 0, SCREEN_W, 32, BAR);
    gfx_text(c, 52, 6, "SUP ESP32", WHITE, 3, 9);
    char s[24];
    snprintf(s, sizeof(s), "%d IN 1", u->count);
    gfx_text(c, 232, 12, s, YELLOW, 1, 12);

    if (u->screen == UI_LIST) draw_list(u, c);
    else if (u->screen == UI_INFO) draw_info(u, c);
    else draw_colors(c);

    gfx_text(c, 8, 214, "WIFI " WIFI_SSID "  PASS " WIFI_PASS, CYAN, 1, 52);
    gfx_text(c, 8, 226, u->screen == UI_LIST ? "HTTP://192.168.4.1   A-OPEN"
                                              : "HTTP://192.168.4.1   B-BACK", GREY, 1, 52);
}
