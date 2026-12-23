#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCREEN_W 320
#define SCREEN_H 240

// RGB565 с переставленными байтами: так он уходит по SPI
#define RGB(r, g, b) ((uint16_t)(((r) & 0xF8) | ((g) >> 5) | (((g) & 0x1C) << 11) | (((b) & 0xF8) << 5)))

// Горизонтальная полоса экрана: строки y0 .. y0+h-1
typedef struct {
    uint16_t *px;
    int y0, h;
} canvas_t;

void gfx_fill(canvas_t *c, int x, int y, int w, int h, uint16_t color);
void gfx_text(canvas_t *c, int x, int y, const char *s, uint16_t color, int scale, int max_chars);
// Средний шрифт 8x14 со строчными буквами
void gfx_label(canvas_t *c, int x, int y, const char *s, uint16_t color, int max_chars);

#ifdef __cplusplus
}
#endif
