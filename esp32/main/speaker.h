#pragma once
// Динамик на GPIO26 (ЦАП). Подключать через резистор 100-220 Ом или усилитель!
#include <stddef.h>
#include <stdint.h>

void speaker_init(void);
// pcm — отсчёты APU (128 = тишина); не блокирует, лишнее отбрасывается
void speaker_write(const uint8_t *pcm, size_t len);
