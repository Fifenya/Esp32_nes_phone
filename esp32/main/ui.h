#pragma once
#include "gfx.h"
#include "rom.h"

#define UI_MAX_GAMES 128
#define UI_ROWS 12
#define UI_EXTRA 3   // пункты после игр: тест цветов, динамик, порядок цветов

typedef enum { UI_LIST, UI_INFO, UI_COLORS } ui_screen_t;

typedef struct {
    ui_screen_t screen;
    char games[UI_MAX_GAMES][ROM_NAME_MAX];
    int count, cursor, top;
    rom_info_t info;
    char message[48];   // почему игра не запустилась
    bool speaker;       // звук на GPIO26
    bool bgr;           // порядок цветов панели
} ui_t;

// pressed — только что нажатые кнопки. true — выбрана игра под курсором
bool ui_input(ui_t *u, uint8_t pressed);
void ui_clamp(ui_t *u);
void ui_draw(const ui_t *u, canvas_t *c);
