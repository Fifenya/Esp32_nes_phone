#include "emu.h"
#include <new>
#include "gfx.h"
#include "nes/nes_core.h"
#include "sms/sms.h"

// Палитра NTSC PPU 2C02 (общепринятое RGB-приближение)
#define C(v) RGB(((v) >> 16) & 0xFF, ((v) >> 8) & 0xFF, (v) & 0xFF)
static const uint16_t kPalette[64] = {
    C(0x626262), C(0x001FB2), C(0x2404C8), C(0x5200B2), C(0x730076), C(0x800024), C(0x730B00), C(0x522800),
    C(0x244400), C(0x005700), C(0x005C00), C(0x005324), C(0x003C76), C(0), C(0), C(0),
    C(0xABABAB), C(0x0D57FF), C(0x4B30FF), C(0x8A13FF), C(0xBC08D6), C(0xD21269), C(0xC72E00), C(0x9D5400),
    C(0x607B00), C(0x209800), C(0x00A300), C(0x009942), C(0x007DB4), C(0), C(0), C(0),
    C(0xFFFFFF), C(0x53AEFF), C(0x9085FF), C(0xD365FF), C(0xFF57FF), C(0xFF5DCF), C(0xFF7757), C(0xFA9E00),
    C(0xBDC700), C(0x7AE700), C(0x43F611), C(0x26EF7E), C(0x2CD5F6), C(0x4E4E4E), C(0), C(0),
    C(0xFFFFFF), C(0xB6E1FF), C(0xCED1FF), C(0xE9C3FF), C(0xFFBCFF), C(0xFFBDF4), C(0xFFC6C3), C(0xFFD59A),
    C(0xE9E681), C(0xCEF481), C(0xB6FB9A), C(0xA9FAC3), C(0xA9F0F4), C(0xB8B8B8), C(0), C(0),
};

static Nes nes;
static uint8_t chrRam[8192];

static bool parse(const uint8_t *h, size_t size, NesRom &r, char *msg, size_t cap)
{
    if (size < 16) { snprintf(msg, cap, "File too short"); return false; }
    if (!nesParseHeader(h, r, msg, cap)) return false;
    const size_t need = 16u + (r.trainer ? 512u : 0u) + r.prgBytes + r.chrBytes;
    if (size < need) { snprintf(msg, cap, "File is truncated"); return false; }
    return true;
}

static emu_system_t current = EMU_NES;
static Sms *sms;                       // ~33 КБ, только пока идёт игра Sega

bool emu_check(emu_system_t sys, const uint8_t header[16], size_t size, char *msg, size_t cap)
{
    if (sys == EMU_NES) {
        NesRom r;
        return parse(header, size, r, msg, cap);
    }
    if (size < 8192) { snprintf(msg, cap, "File too short"); return false; }
    return true;
}

void emu_close(void)
{
    delete sms;
    sms = nullptr;
}

bool emu_insert(emu_system_t sys, const uint8_t *image, size_t size, char *msg, size_t cap)
{
    emu_close();
    current = sys;
    if (!emu_check(sys, image, size, msg, cap)) return false;
    if (sys != EMU_NES) {
        sms = new (std::nothrow) Sms();
        if (!sms) { snprintf(msg, cap, "Not enough memory"); return false; }
        sms->load(image, (uint32_t)size, sys == EMU_GG, sys == EMU_SG);
        return true;
    }
    NesRom r;
    if (!parse(image, size, r, msg, cap)) return false;
    const uint8_t *prg = image + 16 + (r.trainer ? 512 : 0);
    memset(chrRam, 0, sizeof(chrRam));
    // в CHR-ROM ядро не пишет (chrWritable=false), поэтому const можно снять
    uint8_t *chr = r.chrBytes ? const_cast<uint8_t *>(prg + r.prgBytes) : chrRam;
    nes.ppu.rgb = kPalette;
    nes.insert(r, const_cast<uint8_t *>(prg), chr);
    if (r.trainer) memcpy(nes.sram + 0x1000, image + 16, 512);
    return true;
}

void emu_video(int *width, int *height)
{
    *width = current == EMU_GG ? 240 : 256;
    *height = current == EMU_NES ? 240 : current == EMU_GG ? 216 : 192;
}

void emu_frame(uint8_t pad, uint16_t *(*line)(int y), void (*done)(int y), uint8_t *audio)
{
    const int samples = audio ? EMU_AUDIO_SAMPLES : 0;
    if (current != EMU_NES) {
        // порт $DC: вверх, вниз, влево, вправо, кнопка 1 (B), кнопка 2 (A); 0 = нажато
        uint8_t p = (pad >> 4) & 0x0F;
        if (pad & 2) p |= 0x10;
        if (pad & 1) p |= 0x20;
        sms->pad = (uint8_t)~p;
        sms->start = (pad & 8) && !(pad & 4);     // Select+Start — выход, не пауза
        sms->runFrame(line != nullptr, line, done, audio, samples);
        return;
    }
    uint8_t p = 0;                       // у ядра NES обратный порядок битов
    for (int i = 0; i < 8; i++) p |= ((pad >> i) & 1) << (7 - i);
    nes.pad = p;
    nes.runFrame(line != nullptr, line, done, audio, samples);
}

void emu_reset(void)
{
    if (current == EMU_NES) nes.reset();
    else sms->reset();
}

uint8_t *emu_sram(void) { return current == EMU_NES ? nes.sram : sms->cart; }
bool emu_has_battery(void) { return current == EMU_NES ? nes.rom.battery : true; }
bool emu_sram_dirty(void) { return current == EMU_NES ? nes.sramDirty : sms->sramDirty; }
