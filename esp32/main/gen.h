#pragma once
// Sega Mega Drive / Genesis. На ESP32-S3 всё есть; на ESP32 без PSRAM урезанный вариант:
// картридж во флеш-памяти, без FM-звука
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GEN_MAX_ROM (4u * 1024 * 1024)

// Выделяет 128 КБ оперативной памяти приставки; false — не хватило
bool gen_reserve(void);

// rom — файл целиком, живёт до gen_close. swapped = false: память изменяемая, байты
// переставляются на месте; true: пары байтов уже переставлены (копия во флеш-памяти)
bool gen_insert(uint8_t *rom, size_t size, bool swapped, char *msg, size_t cap);
void gen_close(void);
void gen_reset(void);
// Картинка всегда 320 в ширину; высота 224 или 240
void gen_video(int *width, int *height);
// Те же правила, что у emu_frame
void gen_frame(uint8_t pad, uint16_t *(*line)(int y), void (*done)(int y), uint8_t *audio);
