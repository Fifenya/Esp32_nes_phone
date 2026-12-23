#pragma once
// C-интерфейс к ядру NES
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EMU_SRAM_SIZE 8192
#define EMU_AUDIO_SAMPLES 367   // за кадр: ~22050 Гц, 8 бит, моно

// Проверка заголовка и длины файла; msg — причина отказа
bool emu_check(const uint8_t header[16], size_t size, char *msg, size_t cap);
// image — весь файл .nes, должен жить, пока идёт игра
bool emu_insert(const uint8_t *image, size_t size, char *msg, size_t cap);
// pad — биты из input.h; line(y) — буфер на 256 пикселей, NULL-функция = не рисовать
// audio — EMU_AUDIO_SAMPLES байт или NULL
void emu_frame(uint8_t pad, uint16_t *(*line)(int y), void (*done)(int y), uint8_t *audio);
void emu_reset(void);
uint8_t *emu_sram(void);
bool emu_has_battery(void);
bool emu_sram_dirty(void);

#ifdef __cplusplus
}
#endif
