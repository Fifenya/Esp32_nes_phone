// Проверка Sega Mega Drive на крошечной самодельной программе
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "emu.h"
#include "gen.h"

static uint8_t rom[0x10000];
static unsigned pc = 0x200;
static void w16(unsigned v) { rom[pc++] = v >> 8; rom[pc++] = v; }
static void w32(unsigned v) { w16(v >> 16); w16(v & 0xFFFF); }
static void movew(unsigned v, unsigned a) { w16(0x33FC); w16(v); w32(a); }   // MOVE.W #v,(a).L
static void movel(unsigned v, unsigned a) { w16(0x23FC); w32(v); w32(a); }   // MOVE.L #v,(a).L
static void moveb(unsigned v, unsigned a) { w16(0x13FC); w16(v); w32(a); }   // MOVE.B #v,(a).L

static uint16_t frame[224][320];
static uint16_t *line(int y) { return frame[y]; }

int main(void)
{
    static const uint8_t vec[8] = {0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x02, 0x00};
    memcpy(rom, vec, 8);
    memcpy(rom + 0x100, "SEGA MEGA DRIVE ", 16);
    memcpy(rom + 0x1F0, "JUE", 3);
    // VDP: режим 5, экран включён, 320 точек
    movew(0x8004, 0xC00004); movew(0x8144, 0xC00004); movew(0x8C81, 0xC00004);
    movew(0x8F02, 0xC00004); movew(0x8700, 0xC00004);
    // цвет фона (номер 0) — красный
    movel(0xC0000000, 0xC00004); movew(0x000E, 0xC00000);
    // Z80: взять шину, записать программу, отпустить. LD A,0x5A; LD (0x1000),A; HALT
    movew(0x0100, 0xA11200); movew(0x0100, 0xA11100);
    static const uint8_t z80[] = {0x3E, 0x5A, 0x32, 0x00, 0x10, 0x76};
    for (unsigned i = 0; i < sizeof(z80); i++) moveb(z80[i], 0xA00000 + i);
    movew(0x0000, 0xA11200); movew(0x0100, 0xA11200); movew(0x0000, 0xA11100);
    // подождать и переписать байт, который оставил Z80, в цвет фона: ждём 0x5A -> зелёный
    unsigned loop = pc;
    movew(0x0100, 0xA11100);
    w16(0x0C39); w16(0x005A); w32(0xA01000);                 // CMPI.B #$5A,($A01000).L
    w16(0x6600); unsigned bne = pc; w16(0);                  // BNE release
    movel(0xC0000000, 0xC00004); movew(0x00E0, 0xC00000);    // зелёный
    unsigned rel = pc;
    rom[bne] = (rel - bne) >> 8; rom[bne + 1] = (rel - bne);
    movew(0x0000, 0xA11100);
    w16(0x6000); w16((uint16_t)(loop - pc));                 // BRA loop

    char msg[64];
    uint8_t *copy = malloc(sizeof(rom));
    memcpy(copy, rom, sizeof(rom));
    assert(gen_insert(copy, sizeof(rom), false, msg, sizeof(msg)));
    uint8_t audio[EMU_AUDIO_SAMPLES];
    for (int i = 0; i < 10; i++) gen_frame(0, line, NULL, audio);
    printf("pixel %04X audio %d\n", frame[100][160], audio[10]);
    assert(frame[100][160] == 0x0007);          // зелёный (RGB565 0x0700), байты переставлены
    assert(frame[0][0] == 0x0007 && frame[223][319] == 0x0007);
    gen_reset();
    gen_frame(0x3F, NULL, NULL, NULL);
    gen_close();
    free(copy);
    // ESP32 без PSRAM: пары байтов переставлены заранее, картридж только для чтения
    uint8_t *flash = malloc(sizeof(rom));
    for (size_t i = 0; i < sizeof(rom); i++) flash[i] = rom[i ^ 1];
    memset(frame, 0, sizeof(frame));
    assert(gen_insert(flash, sizeof(rom), true, msg, sizeof(msg)));
    for (int i = 0; i < 10; i++) gen_frame(0, line, NULL, audio);
    assert(frame[100][160] == 0x0007);
    gen_close();
    free(flash);
    memset(rom + 0x100, 0, 16);
    assert(!gen_insert(rom, sizeof(rom), false, msg, sizeof(msg)));
    puts("OK");
    return 0;
}
