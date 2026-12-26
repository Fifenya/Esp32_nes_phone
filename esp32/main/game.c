#include "game.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "emu.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "gen.h"
#include "input.h"
#include "lcd.h"
#include "speaker.h"
#include "web.h"

#if CONFIG_IDF_TARGET_ESP32S3
#define STRIP 16
#else
#define STRIP 8                      // меньше строк за раз — экономия памяти
#endif
#define FRAME_US 16639               // 60,1 кадра в секунду (NTSC)

#define AUDIO_FRAMES 3               // отправка порциями по ~50 мс
#if CONFIG_IDF_TARGET_ESP32S3
#define GEN_IN_PSRAM 1               // картридж Mega Drive в PSRAM
#else
#define GEN_IN_PSRAM 0               // картридж во флеш-памяти, после игры перезагрузка
#endif

static uint16_t *strips[2];
static int cur;
static int width, height, left, top;   // окно картинки на экране

static uint16_t fps_img[32 * 12];      // счётчики поверх картинки во весь экран
static bool fps_overlay;

static uint16_t *line_buf(int y) { return strips[cur] + (y % STRIP) * width; }

static void line_done(int y)
{
    if (y % STRIP != STRIP - 1 && y != height - 1) return;
    int first = y - y % STRIP;
    if (fps_overlay)
        for (int i = first; i < 12 && i <= y; i++)
            memcpy(strips[cur] + (i - first) * width, fps_img + i * 32, 64);
    lcd_blit(left, top + first, width, y - first + 1, strips[cur]);
    cur ^= 1;
}

static void draw_black(const void *ctx, canvas_t *c)
{
    gfx_fill(c, 0, 0, SCREEN_W, SCREEN_H, RGB(0, 0, 0));
    if (ctx) gfx_label(c, 124, 112, ctx, RGB(255, 255, 255), 10);
}

// Счётчики в левом поле: кадры эмуляции и нарисованные кадры за секунду
static void show_fps(int emulated, int drawn)
{
    static uint16_t tmp[SCREEN_W * 12];   // здесь рисуются цифры
    if (width == SCREEN_W) {       // боковых полей нет: цифры «эмуляция/отрисовка» в углу картинки
        canvas_t c = {.px = tmp, .y0 = 0, .h = 12};
        char s[12];
        gfx_fill(&c, 0, 0, 32, 12, RGB(0, 0, 0));
        snprintf(s, sizeof(s), "%d", drawn);       // нарисованные кадры
        gfx_label(&c, 4, 0, s, RGB(120, 120, 120), 3);
        for (int y = 0; y < 12; y++) memcpy(fps_img + y * 32, tmp + y * SCREEN_W, 64);
        fps_overlay = true;
        printf("fps: emulated %d, drawn %d\n", emulated, drawn);
        return;
    }
    static DMA_ATTR uint16_t out[32 * 16];
    lcd_wait();
    for (int i = 0; i < 2; i++) {
        canvas_t c = {.px = tmp, .y0 = 0, .h = 12};
        char s[12];
        snprintf(s, sizeof(s), "%d", i ? drawn : emulated);
        gfx_fill(&c, 0, 0, 32, 12, RGB(0, 0, 0));
        gfx_label(&c, 4, 0, s, RGB(120, 120, 120), 3);
        memset(out, 0, sizeof(out));
        for (int y = 0; y < 12; y++) memcpy(out + y * 32, tmp + y * SCREEN_W, 64);
        lcd_blit(0, i * 16, 32, 16, out);
        lcd_wait();
    }
}

// Копирует файл в раздел romrun и отображает его в память
static const uint8_t *load_rom(const char *name, emu_system_t sys, bool gen, size_t *size, esp_partition_mmap_handle_t *map,
                               char *msg, size_t cap)
{
    char path[80];
    static uint8_t buf[4096];
    struct stat st;
    snprintf(path, sizeof(path), STORAGE "/%s", name);
    const esp_partition_t *part =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "romrun");
    FILE *f = stat(path, &st) == 0 ? fopen(path, "rb") : NULL;
    if (!f || !part) {
        snprintf(msg, cap, f ? "No romrun partition" : "Cannot open file");
        if (f) fclose(f);
        return NULL;
    }
    *size = (size_t)st.st_size;
    size_t n = fread(buf, 1, 16, f);
    if (n != 16 || (!gen && !emu_check(sys, buf, *size, msg, cap))) {
        if (n != 16) snprintf(msg, cap, "File too short");
        fclose(f);
        return NULL;
    }
    if (*size > part->size) {
        snprintf(msg, cap, "ROM is too big for this board");
        fclose(f);
        return NULL;
    }
    rewind(f);
    size_t done = 0;
    bool ok = esp_partition_erase_range(part, 0, (*size + 4095) & ~4095u) == ESP_OK;
    while (ok && done < *size) {
        n = fread(buf, 1, sizeof(buf), f);
        size_t len = n;
        if (gen) {                   // ядру Mega Drive нужны переставленные пары байтов
            if (len & 1) buf[len++] = 0;
            for (size_t i = 0; i < len; i += 2) {
                uint8_t t = buf[i];
                buf[i] = buf[i + 1];
                buf[i + 1] = t;
            }
        }
        ok = n && esp_partition_write(part, done, buf, len) == ESP_OK;
        done += n;
    }
    fclose(f);
    const void *ptr = NULL;
    if (!ok || esp_partition_mmap(part, 0, *size, ESP_PARTITION_MMAP_DATA, &ptr, map) != ESP_OK) {
        snprintf(msg, cap, "Flash write failed");
        return NULL;
    }
    return ptr;
}

#if GEN_IN_PSRAM
// Mega Drive читает картридж из внешней ОЗУ: ядро переставляет в нём байты
static uint8_t *load_psram(const char *name, size_t *size, char *msg, size_t cap)
{
    char path[80];
    struct stat st;
    snprintf(path, sizeof(path), STORAGE "/%s", name);
    FILE *f = stat(path, &st) == 0 ? fopen(path, "rb") : NULL;
    if (!f) {
        snprintf(msg, cap, "Cannot open file");
        return NULL;
    }
    *size = (size_t)st.st_size;
    uint8_t *rom = NULL;
    if (*size <= GEN_MAX_ROM)   // с запасом до границы 64 КБ
        rom = heap_caps_calloc(1, (*size + 0xFFFF) & ~0xFFFFu, MALLOC_CAP_SPIRAM);
    if (!rom || fread(rom, 1, *size, f) != *size) {
        snprintf(msg, cap, *size > GEN_MAX_ROM ? "ROM is too big" : rom ? "Read failed" : "No PSRAM");
        free(rom);
        rom = NULL;
    }
    fclose(f);
    return rom;
}
#endif

static void save_path(const char *name, char *out, size_t cap)
{
    snprintf(out, cap, STORAGE "/%s.sav", name);
}

bool game_run(const char *name, bool speaker, char *msg, size_t cap)
{
    size_t size = 0;
    esp_partition_mmap_handle_t map;
    lcd_render(draw_black, "Loading...");
    const char *ext = strrchr(name, '.');
    emu_system_t sys = ext && !strcasecmp(ext, ".sms") ? EMU_SMS
                     : ext && !strcasecmp(ext, ".gg") ? EMU_GG
                     : ext && !strcasecmp(ext, ".sg") ? EMU_SG : EMU_NES;
    const bool gen = ext && (!strcasecmp(ext, ".gen") || !strcasecmp(ext, ".md"));
    for (int i = 0; i < 2; i++) {
        const int w = GEN_IN_PSRAM || gen ? 320 : 256;
        if (!strips[i]) strips[i] = heap_caps_malloc(w * STRIP * 2, MALLOC_CAP_DMA);
        assert(strips[i]);
    }
    fps_overlay = false;
    uint8_t *cart = NULL;            // только для картриджа в PSRAM
    bool mapped = false;
#if GEN_IN_PSRAM
    if (gen) {
        cart = load_psram(name, &size, msg, cap);
        if (!cart) return false;
        if (!gen_insert(cart, size, false, msg, cap)) {
            free(cart);
            return false;
        }
        gen_video(&width, &height);
    }
#endif
    if (!gen || !GEN_IN_PSRAM) {
        const uint8_t *rom = load_rom(name, sys, gen, &size, &map, msg, cap);
        if (!rom) return false;
        mapped = true;
        if (gen ? !gen_insert((uint8_t *)rom, size, true, msg, cap)
                : !emu_insert(sys, rom, size, msg, cap)) {
            esp_partition_munmap(map);
            return false;
        }
        if (gen) gen_video(&width, &height);
        else emu_video(&width, &height);
    }
    left = (SCREEN_W - width) / 2;
    top = (SCREEN_H - height) / 2;

    char path[96];
    save_path(name, path, sizeof(path));
    const bool battery = !gen && emu_has_battery();   // сохранений Mega Drive пока нет
    if (battery) {
        FILE *f = fopen(path, "rb");
        if (f) {
            if (fread(emu_sram(), 1, EMU_SRAM_SIZE, f) != EMU_SRAM_SIZE)
                memset(emu_sram(), 0, EMU_SRAM_SIZE);
            fclose(f);
        }
    }

    lcd_render(draw_black, NULL);
    while (input_get() & (BTN_A | BTN_START)) vTaskDelay(pdMS_TO_TICKS(10));

    int64_t next = esp_timer_get_time(), second = next;
    int exit_hold = 0, frames = 0, drawn = 0, skipped = 0, sound_frames = 0;
    static uint8_t sound[EMU_AUDIO_SAMPLES * AUDIO_FRAMES];
    input_command();                  // команды, нажатые до запуска, не нужны
    bool reboot = false;
    for (;;) {
        uint8_t pad = input_get();
        if ((pad & (BTN_SELECT | BTN_START)) == (BTN_SELECT | BTN_START)) {
            if (++exit_hold >= 60) break;
        } else exit_hold = 0;
        int cmd = input_command();
        if (cmd == CMD_MENU) break;
        if (cmd == CMD_REBOOT) {          // сначала выйти, чтобы записать сохранение
            reboot = true;
            break;
        }
        if (cmd == CMD_RESET) {
            if (gen) gen_reset();
            else emu_reset();
        }

        uint8_t *audio = NULL;
        bool web = web_audio_wanted();
        if (!web) sound_frames = 0;
        if (web || speaker) audio = sound + sound_frames * EMU_AUDIO_SAMPLES;

        // Кадр идёт по SPI ~25 мс: рисуем не чаще чем через один.
        // Отстаём — пропускаем отрисовку, но не больше трёх кадров подряд.
        bool late = esp_timer_get_time() > next + FRAME_US;
        bool draw = skipped >= 1 && (!late || skipped >= 3);
        if (gen) gen_frame(pad, draw ? line_buf : NULL, draw ? line_done : NULL, audio);
        else
            emu_frame(pad, draw ? line_buf : NULL, draw ? line_done : NULL, audio);
        if (draw) {
            drawn++;
            skipped = 0;
        } else {
            skipped++;
        }
        frames++;
        if (audio && speaker) speaker_write(audio, EMU_AUDIO_SAMPLES);
        if (audio && web && ++sound_frames == AUDIO_FRAMES) {
            web_audio_send(sound, sizeof(sound));
            sound_frames = 0;
        }

        int64_t now = esp_timer_get_time();
        if (now - second >= 1000000) {
            show_fps(frames, drawn);
            frames = drawn = 0;
            second = now;
        }
        next += FRAME_US;
        if (now - next > 100000) next = now;   // сильно отстали — не догоняем
        while (next - esp_timer_get_time() > 1500) vTaskDelay(1);
        while (esp_timer_get_time() < next) {}
    }
    lcd_wait();

    if (battery && emu_sram_dirty()) {
        FILE *f = fopen(path, "wb");
        if (f) {
            fwrite(emu_sram(), 1, EMU_SRAM_SIZE, f);
            fclose(f);
        }
    }
    if (gen) gen_close();
    else emu_close();
    free(cart);
    if (mapped) esp_partition_munmap(map);
    if (reboot) esp_restart();
    while (input_get()) vTaskDelay(pdMS_TO_TICKS(10));
    return true;
}
