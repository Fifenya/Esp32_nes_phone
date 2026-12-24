#pragma once
// WROOM-32: ЦАП на GPIO26 (через резистор или усилитель). S3: I2S на MAX98357A.
#include <stddef.h>
#include <stdint.h>

void speaker_init(void);
// pcm — отсчёты APU (128 = тишина); не блокирует, лишнее отбрасывается
void speaker_write(const uint8_t *pcm, size_t len);
