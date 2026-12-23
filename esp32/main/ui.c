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
    int items = u->count + UI_EXTRA;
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
    int items = u->count + UI_EXTRA;
    if (pressed & BTN_UP)    u->cursor = (u->cursor + items - 1) % items;
    if (pressed & (BTN_DOWN | BTN_SELECT)) u->cursor = (u->cursor + 1) % items;
    if (pressed & BTN_LEFT)  u->cursor -= UI_ROWS;
    if (pressed & BTN_RIGHT) u->cursor += UI_ROWS;
    ui_clamp(u);
    if (pressed & (BTN_A | BTN_START)) {
        if (u->cursor == u->count) u->screen = UI_COLORS;
        else if (u->cursor == u->count + 1) u->speaker = !u->speaker;
        else if (u->cursor == u->count + 2) u->bgr = !u->bgr;
        else return true;
    }
    return false;
}

static void draw_list(const ui_t *u, canvas_t *c)
{
    char num[16];
    for (int row = 0; row < UI_ROWS && u->top + row < u->count + UI_EXTRA; row++) {
        int i = u->top + row, y = 38 + row * 14;
        bool sel = i == u->cursor;
        if (sel) {
            gfx_fill(c, 8, y, 304, 14, SEL);
            gfx_label(c, 12, y, ">", YELLOW, 1);
        }
        snprintf(num, sizeof(num), "%03d.", i + 1);
        gfx_label(c, 24, y, num, sel ? YELLOW : CYAN, 4);
        char name[ROM_NAME_MAX];
        if (i == u->count) snprintf(name, sizeof(name), "COLOR TEST");
        else if (i == u->count + 2) snprintf(name, sizeof(name), "PANEL COLOR ORDER: %s", u->bgr ? "BGR" : "RGB");
        else if (i > u->count) snprintf(name, sizeof(name), "SPEAKER (GPIO26): %s", u->speaker ? "ON" : "OFF");
        else {
            snprintf(name, sizeof(name), "%s", u->games[i]);
            char *dot = strrchr(name, '.');
            if (dot) *dot = 0;
        }
        gfx_label(c, 64, y, name, sel ? YELLOW : WHITE, 31);
    }
    if (!u->count) gfx_label(c, 24, 100, "No games yet. Upload a ROM from the web page.", GREY, 36);
}

static void draw_info(const ui_t *u, canvas_t *c)
{
    char s[64];
    gfx_label(c, 16, 48, u->games[u->cursor], YELLOW, 36);
    snprintf(s, sizeof(s), "Format: %s", u->info.format);
    gfx_label(c, 16, 76, s, WHITE, 36);
    snprintf(s, sizeof(s), "Size: %u KB", (u->info.size + 1023) / 1024);
    gfx_label(c, 16, 92, s, WHITE, 36);
    if (u->info.mapper >= 0) {
        snprintf(s, sizeof(s), "Mapper: %d", u->info.mapper);
        gfx_label(c, 16, 108, s, WHITE, 36);
        snprintf(s, sizeof(s), "PRG %u KB  CHR %u KB", u->info.prg_kb, u->info.chr_kb);
        gfx_label(c, 16, 124, s, WHITE, 36);
    }
    gfx_label(c, 16, 160, u->message, RGB(255, 112, 112), 36);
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
    gfx_text(c, (SCREEN_W - 18 * (int)strlen(CONSOLE_NAME)) / 2, 6, CONSOLE_NAME, WHITE, 3, 9);
    char s[24];
    snprintf(s, sizeof(s), "%d IN 1", u->count);
    gfx_text(c, 232, 12, s, YELLOW, 1, 12);

    if (u->screen == UI_LIST) draw_list(u, c);
    else if (u->screen == UI_INFO) draw_info(u, c);
    else draw_colors(c);

    gfx_text(c, 8, 214, "WIFI " WIFI_SSID "  PASS " WIFI_PASS, CYAN, 1, 52);
    gfx_text(c, 8, 226, u->screen == UI_LIST ? "HTTP://192.168.4.1  A-PLAY  SEL+START-EXIT"
                                              : "HTTP://192.168.4.1   B-BACK", GREY, 1, 52);
}
