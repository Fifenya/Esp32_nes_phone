// Ядро на компьютере: CPU, NMI, ввод, вывод кадра, мапперы
#include <assert.h>
#include <stdio.h>
#include "../main/emu.cpp"

static uint16_t screen[240 * 256];
static int lines;
static uint16_t *line(int y) { return screen + y * 256; }
static void done(int) { lines++; }

int main()
{
    static uint8_t img[16 + 32768 + 8192];
    memcpy(img, "NES\x1a\x02\x01", 6);
    uint8_t *prg = img + 16;
    memset(prg, 0xEA, 32768);
    const uint8_t code[] = {
        0x78, 0xD8, 0xA2, 0xFF, 0x9A, 0x2C, 2, 0x20, 0x10, 0xFB, 0x2C, 2, 0x20, 0x10, 0xFB,
        0xA9, 0x3F, 0x8D, 6, 0x20, 0xA9, 0x00, 0x8D, 6, 0x20,      // адрес палитры
        0xA9, 0x01, 0x8D, 7, 0x20, 0xA9, 0x16, 0x8D, 7, 0x20, 0x8D, 7, 0x20, 0x8D, 7, 0x20,
        0xA9, 0x00, 0x8D, 6, 0x20, 0x8D, 6, 0x20,                 // прокрутка в ноль
        0xA9, 0x80, 0x8D, 0, 0x20, 0xA9, 0x0A, 0x8D, 1, 0x20, 0x4C, 0x3B, 0x80};
    memcpy(prg, code, sizeof(code));
    // NMI: счётчик в $00, A-кнопка в $01
    const uint8_t nmi[] = {0xE6, 0, 0xA9, 1, 0x8D, 0x16, 0x40, 0xA9, 0, 0x8D, 0x16, 0x40,
                           0xAD, 0x16, 0x40, 0x85, 1, 0x40};
    memcpy(prg + 0x100, nmi, sizeof(nmi));
    prg[0x7FFA] = 0; prg[0x7FFB] = 0x81; prg[0x7FFC] = 0; prg[0x7FFD] = 0x80;
    memset(prg + 32768, 0xF0, 8192);   // тайл 0: левая половина цвет 3

    char msg[48];
    assert(!emu_check(img, 100, msg, sizeof(msg)));
    assert(emu_insert(img, sizeof(img), msg, sizeof(msg)));
    for (int i = 0; i < 120; i++) emu_frame(1 /* BTN_A */, i & 1 ? line : nullptr, done, nullptr);
    assert(nes.ram[0] >= 115 && nes.ram[0] <= 119);
    assert((nes.ram[1] & 1) == 1);
    assert(lines == 60 * 240);
    assert(screen[0] == kPalette[0x16] && screen[4] == kPalette[0x01]);

    // звук: включаем pulse 1 и ждём меняющийся сигнал
    uint8_t pcm[EMU_AUDIO_SAMPLES];
    nes.write(0x4015, 1); nes.write(0x4000, 0xBF); nes.write(0x4002, 0xFD); nes.write(0x4003, 0x08);
    emu_frame(0, nullptr, done, pcm);
    int lo = 255, hi = 0;
    for (uint8_t v : pcm) { if (v < lo) lo = v; if (v > hi) hi = v; }
    assert(lo == 128 && hi > 140);
    emu_reset();
    assert(nes.ram[0] == 0);

    static uint8_t big[131072], ch[16384];
    NesRom r; r.prgBytes = sizeof(big); r.chrBytes = sizeof(ch);
    auto insert = [&](int m) { r.mapper = m; nes.insert(r, big, ch); };
    insert(4); nes.write(0x8000, 6); nes.write(0x8001, 3); assert(nesPrgMap[0] == big + 3 * 8192);
    insert(66); nes.write(0x8000, 0x21); assert(nesPrgMap[0] == big + 2 * 32768 && nesChrMap[0] == ch + 8192);
    insert(71); nes.write(0xC000, 3); assert(nesPrgMap[0] == big + 3 * 16384);
    insert(87); nes.write(0x6000, 2); assert(nesChrMap[0] == ch + 8192);
    insert(140); nes.write(0x6000, 0x10); assert(nesPrgMap[0] == big + 32768);
    insert(180); nes.write(0x8000, 2); assert(nesPrgMap[2] == big + 2 * 16384);
    insert(206); nes.write(0x8000, 7); nes.write(0x8001, 5); assert(nesPrgMap[1] == big + 5 * 8192);
    puts("OK");
}
