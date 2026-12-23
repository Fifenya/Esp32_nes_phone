#pragma once
#include "gfx.h"
#include "rom.h"

#define UI_MAX_GAMES 128
#define UI_ROWS 9

typedef enum { UI_LIST, UI_INFO, UI_COLORS } ui_screen_t;

typedef struct {
    ui_screen_t screen;
    char games[UI_MAX_GAMES][ROM_NAME_MAX];
    int count, cursor, top;
    rom_info_t info;
} ui_t;

// Пунктов в списке на один больше, чем игр: последний — тест цветов.
// pressed — только что нажатые кнопки. true — игра выбрана, надо заполнить info
bool ui_input(ui_t *u, uint8_t pressed);
void ui_clamp(ui_t *u);
void ui_draw(const ui_t *u, canvas_t *c);
