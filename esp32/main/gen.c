#include "gen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "emu.h"
#include "input.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
// Быстрая внутренняя ОЗУ, а если её не хватает — внешняя
static void *mem(size_t n)
{
    void *p = heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return p ? p : heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
}
#else
#define mem malloc
#endif
#include "gwenesis_bus.h"
#include "gwenesis_io.h"
#include "gwenesis_sn76489.h"
#include "gwenesis_vdp.h"
#include "m68k.h"
#include "ym2612.h"
#include "z80inst.h"

// ядро объявляет эти переменные внешними — они принадлежат программе
int system_clock;
int scan_line;
int16_t gwenesis_sn76489_buffer[GWENESIS_AUDIO_BUFFER_LENGTH_PAL + 8];
int sn76489_index, sn76489_clock;
int16_t gwenesis_ym2612_buffer[GWENESIS_AUDIO_BUFFER_LENGTH_PAL + 8];
int ym2612_index, ym2612_clock;

extern unsigned char *VRAM;
extern unsigned char gwenesis_vdp_regs[0x20];
extern unsigned short gwenesis_vdp_status;
extern unsigned short CRAM565[];
extern int screen_width, screen_height;
extern int hint_pending;
extern int gwenesis_rom_swapped;

#define LINE_PAD 32
static uint8_t pixels[320 + 2 * LINE_PAD];   // одна строка картинки (номера цветов)
static uint8_t buttons_down;

bool gen_reserve(void)
{
    if (!M68K_RAM) M68K_RAM = mem(MAX_RAM_SIZE);
    if (!VRAM) VRAM = mem(VRAM_MAX_SIZE);
    if (M68K_RAM && VRAM) return true;
    gen_close();
    return false;
}

// часть игр пишет " SEGA" со сдвигом
static bool has_sega(const uint8_t *rom, bool swapped)
{
    char head[5];
    for (int i = 0; i < 5; i++) head[i] = rom[(0x100 + i) ^ swapped];
    return !memcmp(head, "SEGA", 4) || !memcmp(head + 1, "SEGA", 4);
}

bool gen_insert(uint8_t *rom, size_t size, bool swapped, char *msg, size_t cap)
{
    if (size < 0x200 || size > GEN_MAX_ROM || !has_sega(rom, swapped)) {
        snprintf(msg, cap, "Not a Mega Drive ROM");
        return false;
    }
    if (!gen_reserve()) {
        snprintf(msg, cap, "Not enough memory");
        return false;
    }
    gwenesis_rom_swapped = swapped;
    memset(VRAM, 0, VRAM_MAX_SIZE);
    buttons_down = 0;
    load_cartridge(rom, size);
    power_on();
    reset_emulation();
    screen_width = 320;
    screen_height = 224;
    return true;
}

void gen_close(void)
{
    free(M68K_RAM);
    free(VRAM);
    M68K_RAM = NULL;
    VRAM = NULL;
}

void gen_reset(void) { reset_emulation(); }

void gen_video(int *width, int *height)
{
    *width = 320;
    *height = 224;
}

static void set_pad(uint8_t pad)
{
    // Кнопок на плате меньше: A — это «C», B — «B», Select — «A», Start — Start
    static const struct { uint8_t bit; uint8_t md; } map[] = {
        {BTN_UP, PAD_UP}, {BTN_DOWN, PAD_DOWN}, {BTN_LEFT, PAD_LEFT}, {BTN_RIGHT, PAD_RIGHT},
        {BTN_B, PAD_B},   {BTN_A, PAD_C},       {BTN_SELECT, PAD_A},  {BTN_START, PAD_S},
    };
    for (unsigned i = 0; i < 8; i++) {
        if (!((pad ^ buttons_down) & map[i].bit)) continue;
        if (pad & map[i].bit) gwenesis_io_pad_press_button(0, map[i].md);
        else gwenesis_io_pad_release_button(0, map[i].md);
    }
    buttons_down = pad;
}

// Строка номеров цветов -> RGB565 в порядке байтов дисплея
static void convert(uint16_t *out)
{
    const int w = screen_width == 256 ? 256 : 320, side = (320 - w) / 2;
    memset(out, 0, side * 2);
    for (int x = 0; x < w; x++) out[side + x] = __builtin_bswap16(CRAM565[pixels[LINE_PAD + x]]);
    memset(out + side + w, 0, side * 2);
}

// Два источника звука -> 8 бит, EMU_AUDIO_SAMPLES отсчётов за кадр
static void mix(uint8_t *audio)
{
    const int fm = ym2612_index, psg = sn76489_index;
    for (int i = 0; i < EMU_AUDIO_SAMPLES; i++) {
        int v = 0;
        if (fm > 0) v += gwenesis_ym2612_buffer[i * fm / EMU_AUDIO_SAMPLES];
        if (psg > 0) v += gwenesis_sn76489_buffer[i * psg / EMU_AUDIO_SAMPLES];
        v = 128 + v / 128;
        audio[i] = v < 0 ? 0 : v > 255 ? 255 : v;
    }
}

void gen_frame(uint8_t pad, uint16_t *(*line)(int y), void (*done)(int y), uint8_t *audio)
{
    set_pad(pad);
    const int lines = REG1_PAL ? LINES_PER_FRAME_PAL : LINES_PER_FRAME_NTSC;
    int hint_counter = gwenesis_vdp_regs[10];
    screen_width = REG12_MODE_H40 ? 320 : 256;
    screen_height = REG1_PAL ? 240 : 224;
    gwenesis_vdp_render_config();
    system_clock = 0;
    zclk = 0;
    ym2612_clock = ym2612_index = 0;
    sn76489_clock = sn76489_index = 0;

    for (scan_line = 0; scan_line < lines;) {
        m68k_run(system_clock + VDP_CYCLES_PER_LINE);
        z80_run(system_clock + VDP_CYCLES_PER_LINE);
        // в режиме 240 строк показываем первые 224
        if (line && scan_line < 224) {
            // ядро пишет в буфер + номер_строки * 320
            memset(pixels, 0, sizeof(pixels));
            gwenesis_vdp_set_buffer((unsigned short *)(pixels + LINE_PAD - scan_line * 320));
            gwenesis_vdp_render_line(scan_line);
            convert(line(scan_line));
            if (done) done(scan_line);
        }
        if (scan_line == 0 || scan_line > screen_height) hint_counter = REG10_LINE_COUNTER;
        if (--hint_counter < 0) {
            if (REG0_LINE_INTERRUPT != 0 && scan_line <= screen_height) {
                hint_pending = 1;
                if ((gwenesis_vdp_status & STATUS_VIRQPENDING) == 0) m68k_update_irq(4);
            }
            hint_counter = REG10_LINE_COUNTER;
        }
        scan_line++;
        if (scan_line == screen_height) {
            if (REG1_VBLANK_INTERRUPT != 0) {
                gwenesis_vdp_status |= STATUS_VIRQPENDING;
                m68k_set_irq(6);
            }
            z80_irq_line(1);
        }
        if (scan_line == screen_height + 1) z80_irq_line(0);
        system_clock += VDP_CYCLES_PER_LINE;
    }
    gwenesis_SN76489_run(system_clock);
    ym2612_run(system_clock);
    m68k.cycles -= system_clock;
    if (audio) mix(audio);
}
