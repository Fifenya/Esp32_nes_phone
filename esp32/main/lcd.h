#pragma once
#include <stdbool.h>
#include "gfx.h"

void lcd_init(void);
// Рисует весь экран полосами; draw вызывается для каждой полосы
void lcd_render(void (*draw)(const void *ctx, canvas_t *c), const void *ctx);
// Асинхронная отправка прямоугольника по DMA. Буфер нельзя менять,
// пока не вызван следующий lcd_blit или lcd_wait.
void lcd_blit(int x, int y, int w, int h, const uint16_t *px);
void lcd_wait(void);
// true — панель с порядком цветов BGR
void lcd_set_bgr(bool bgr);
