#pragma once
// Sega Mega Drive / Genesis (только ESP32-S3 с PSRAM)
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GEN_MAX_ROM (4u * 1024 * 1024)

// rom — файл целиком в изменяемой памяти (байты переставляются на месте), живёт до gen_close
bool gen_insert(uint8_t *rom, size_t size, char *msg, size_t cap);
void gen_close(void);
void gen_reset(void);
// Картинка всегда 320 в ширину; высота 224 или 240
void gen_video(int *width, int *height);
// Те же правила, что у emu_frame
void gen_frame(uint8_t pad, uint16_t *(*line)(int y), void (*done)(int y), uint8_t *audio);
