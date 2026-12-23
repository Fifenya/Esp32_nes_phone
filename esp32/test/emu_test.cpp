// Ядро на компьютере: CPU, NMI, ввод, вывод кадра, мапперы
#include <assert.h>
#include <stdio.h>
#include <initializer_list>
#include "../main/emu.cpp"

static uint16_t screen[240 * 256];
static int lines;
static uint16_t *line(int y) { return screen + y * 256; }
static void done(int) { lines++; }

// Программа для Z80: палитра, один тайл, включить экран и кадровое прерывание
static void sega(char *msg, size_t cap)
{
    static uint8_t rom[32768];
    static uint8_t pcm[EMU_AUDIO_SAMPLES];
    const uint8_t boot[] = {0xF3, 0xED, 0x56, 0xC3, 0x00, 0x01};
    memcpy(rom, boot, sizeof(boot));
    // $0038: читаем статус VDP, считаем прерывания в $C000, читаем кнопки в $C001
    const uint8_t isr[] = {0xF5, 0xDB, 0xBF, 0x21, 0x00, 0xC0, 0x34, 0xDB, 0xDC, 0x32, 0x01, 0xC0, 0xF1, 0xFB, 0xC9};
    memcpy(rom + 0x38, isr, sizeof(isr));
    rom[0x66] = 0xED; rom[0x67] = 0x45;
    int p = 0x100;
    auto emit = [&](std::initializer_list<int> b) { for (int v : b) rom[p++] = (uint8_t)v; };
    auto ctrl = [&](int lo, int hi) { emit({0x3E, lo, 0xD3, 0xBF, 0x3E, hi, 0xD3, 0xBF}); };
    auto data = [&](int v) { emit({0x3E, v, 0xD3, 0xBE}); };
    emit({0x31, 0xF0, 0xDF});
    ctrl(0x04, 0x80); ctrl(0x00, 0x88); ctrl(0x00, 0x89); ctrl(0xFF, 0x82);
    ctrl(0x00, 0xC0); data(0x03); data(0x0C);             // цвет 0 красный, 1 зелёный
    ctrl(0x00, 0x40); for (int i = 0; i < 8; i++) { data(0xF0); data(0); data(0); data(0); }
    emit({0x3E, 0x9F, 0xD3, 0x7F, 0x3E, 0x80, 0xD3, 0x7F, 0x3E, 0x20, 0xD3, 0x7F, 0x3E, 0x90, 0xD3, 0x7F});
    ctrl(0xE0, 0x81);
    emit({0xFB, 0x76, 0x18, 0xFD});

    assert(emu_insert(EMU_SMS, rom, sizeof(rom), msg, cap));
    int w, h;
    emu_video(&w, &h);
    assert(w == 256 && h == 192);
    lines = 0;
    for (int i = 0; i < 60; i++) emu_frame(1 /* A = кнопка 2 */, line, done, pcm);
    assert(sms->ram[0] >= 58 && sms->ram[0] <= 60);
    assert(sms->ram[1] == 0xDF);
    assert(lines == 60 * 192);
    assert(screen[0] == RGB(0, 255, 0) && screen[4] == RGB(255, 0, 0));
    int lo = 255, hi = 0;
    for (uint8_t v : pcm) { if (v < lo) lo = v; if (v > hi) hi = v; }
    assert(lo == 128 && hi == 128 + 31);
    emu_reset();
    assert(sms->ram[0] == 0);

    // банки маппера Sega
    static uint8_t big[8 * 16384];
    for (int i = 0; i < 8; i++) big[i * 16384 + 0x400] = (uint8_t)i;
    assert(emu_insert(EMU_GG, big, sizeof(big), msg, cap));
    sms->wr(0xFFFF, 5); assert(sms->rd(0x8400) == 5);
    sms->wr(0xFFFC, 0x08); sms->wr(0x8000, 42); assert(sms->rd(0x8000) == 42 && sms->cart[0] == 42);
    emu_video(&w, &h);
    assert(w == 240 && h == 216);
    static uint16_t gg[216 * 240];
    static int ggLines;
    emu_frame(0, [](int y) { assert(y >= 0 && y < 216); return gg + y * 240; }, [](int) { ggLines++; }, nullptr);
    assert(ggLines == 216);
    emu_close();
}

static void sg1000(char *msg, size_t cap)
{
    static uint8_t rom[8192];
    rom[0] = 0x76;                                         // HALT: видеопамять заполняем сами
    assert(emu_insert(EMU_SG, rom, sizeof(rom), msg, cap));
    int w, h;
    emu_video(&w, &h);
    assert(w == 256 && h == 192);
    sms->reg[0] = 0x02; sms->reg[1] = 0xC0; sms->reg[2] = 0x0E;   // Graphics II
    sms->reg[3] = 0xFF; sms->reg[4] = 0x03; sms->reg[5] = 0x76; sms->reg[6] = 0x03; sms->reg[7] = 0x01;
    for (int i = 0; i < 8; i++) { sms->vram[i] = 0xF0; sms->vram[0x2000 + i] = 0x84; }  // красный на синем
    for (int i = 0; i < 8; i++) sms->vram[0x1800 + i] = 0xFF;
    const uint8_t sprite[] = {7, 16, 0, 0x0F, 0xD0};      // белый, строки 8..15
    memcpy(sms->vram + 0x3B00, sprite, sizeof(sprite));
    emu_frame(0, line, done, nullptr);
    assert(screen[0] == sms->lut[32 + 8] && screen[4] == sms->lut[32 + 4]);
    assert(screen[8 * 256 + 16] == sms->lut[32 + 15]);
    sms->wr(0xC000, 7); assert(sms->rd(0xC400) == 7);      // 1 КБ ОЗУ зеркалируется
    sms->wr(0x8000, 9); assert(sms->rd(0x8000) == 9);
    emu_close();
}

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
    assert(!emu_check(EMU_NES, img, 100, msg, sizeof(msg)));
    assert(emu_insert(EMU_NES, img, sizeof(img), msg, sizeof(msg)));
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
    sega(msg, sizeof(msg));
    sg1000(msg, sizeof(msg));
    puts("OK");
}
