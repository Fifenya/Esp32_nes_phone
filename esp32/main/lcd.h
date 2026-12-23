#pragma once
#include "gfx.h"

void lcd_init(void);
// Рисует весь экран полосами; draw вызывается для каждой полосы
void lcd_render(void (*draw)(const void *ctx, canvas_t *c), const void *ctx);
