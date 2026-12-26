// FIFENYA: замена YM2612 для ESP32 без PSRAM. FM-звука нет, но регистр состояния
// отвечает так, чтобы звуковые драйверы игр не зависали: "не занят", флаги таймеров мигают.
#include <stdint.h>
#include "ym2612.h"

static unsigned int flags;

void YM2612Init(void) {}
void YM2612Config(unsigned char dac_bits) { (void)dac_bits; }
void YM2612ResetChip(void) { flags = 0; }
void YM2612Write(unsigned int a, unsigned int v, int target) { (void)a; (void)v; (void)target; }
void ym2612_run(int target) { (void)target; }
unsigned int YM2612Read(int target)
{
    (void)target;
    return flags ^= 3;
}
