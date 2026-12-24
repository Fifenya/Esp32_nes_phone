#include "lcd.h"
#include <string.h>
#include <assert.h>
#include "board.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define STRIP 16

static spi_device_handle_t spi;
static uint16_t *strip;
static spi_transaction_t async_t;
static bool async_busy;

static void IRAM_ATTR set_dc(spi_transaction_t *t)
{
    gpio_set_level(PIN_LCD_DC, (int)t->user);
}

void lcd_wait(void)
{
    if (!async_busy) return;
    spi_transaction_t *done;
    ESP_ERROR_CHECK(spi_device_get_trans_result(spi, &done, portMAX_DELAY));
    async_busy = false;
}

static void send(int dc, const void *data, size_t len)
{
    if (!len) return;
    spi_transaction_t t = {.length = len * 8, .tx_buffer = data, .user = (void *)dc};
    ESP_ERROR_CHECK(spi_device_transmit(spi, &t));
}

static void cmd(uint8_t c, const uint8_t *data, size_t len)
{
    static DMA_ATTR uint8_t buf[8];
    buf[0] = c;
    send(0, buf, 1);
    if (len) {
        memcpy(buf, data, len);
        send(1, buf, len);
    }
}

static void add_display(int hz)
{
    spi_device_interface_config_t dev = {
        .clock_speed_hz = hz, .mode = 0, .spics_io_num = PIN_LCD_CS,
        .queue_size = 1, .pre_cb = set_dc,
        .flags = SPI_DEVICE_NO_DUMMY | SPI_DEVICE_HALFDUPLEX,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(LCD_HOST, &dev, &spi));
}

static void window(int x, int y, int w, int h)
{
    int x1 = x + w - 1, y1 = y + h - 1;
    cmd(0x2A, (const uint8_t[]){x >> 8, x & 0xFF, x1 >> 8, x1 & 0xFF}, 4);
    cmd(0x2B, (const uint8_t[]){y >> 8, y & 0xFF, y1 >> 8, y1 & 0xFF}, 4);
    cmd(0x2C, NULL, 0);
}

void lcd_blit(int x, int y, int w, int h, const uint16_t *px)
{
    lcd_wait();
    window(x, y, w, h);
    async_t = (spi_transaction_t){.length = (size_t)w * h * 16, .tx_buffer = px, .user = (void *)1};
    ESP_ERROR_CHECK(spi_device_queue_trans(spi, &async_t, portMAX_DELAY));
    async_busy = true;
}

void lcd_set_bgr(bool bgr)
{
    lcd_wait();
    cmd(0x36, (const uint8_t[]){(uint8_t)(LCD_MADCTL | (bgr ? 0x08 : 0))}, 1);
}

void lcd_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << PIN_LCD_DC | 1ULL << PIN_LCD_RST | 1ULL << PIN_LCD_LED,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    gpio_set_level(PIN_LCD_LED, 1);
#ifdef PIN_TOUCH_CS
    // тач и SD сидят рядом с экраном: пока не используются, отключаем их
    const int idle_cs[] = {PIN_TOUCH_CS, PIN_SD_CS};
    for (int i = 0; i < 2; i++) {
        gpio_reset_pin(idle_cs[i]);
        gpio_set_direction(idle_cs[i], GPIO_MODE_OUTPUT);
        gpio_set_level(idle_cs[i], 1);
    }
#endif

    spi_bus_config_t bus = {
        .mosi_io_num = PIN_LCD_MOSI, .miso_io_num = PIN_LCD_MISO, .sclk_io_num = PIN_LCD_SCK,
        .quadwp_io_num = -1, .quadhd_io_num = -1,
        .max_transfer_sz = SCREEN_W * STRIP * 2,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO));
    add_display(LCD_SPI_HZ);
    strip = heap_caps_malloc(SCREEN_W * STRIP * 2, MALLOC_CAP_DMA);
    assert(strip);

    gpio_set_level(PIN_LCD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_LCD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(150));
    cmd(0x01, NULL, 0);                  // software reset
    vTaskDelay(pdMS_TO_TICKS(150));
    cmd(0x11, NULL, 0);                  // sleep out
    vTaskDelay(pdMS_TO_TICKS(150));
    cmd(0x3A, (const uint8_t[]){0x55}, 1);        // 16 бит на пиксель
    cmd(0x36, (const uint8_t[]){LCD_MADCTL}, 1);  // ориентация
    cmd(0x29, NULL, 0);                  // display on
}

void lcd_render(void (*draw)(const void *ctx, canvas_t *c), const void *ctx)
{
    lcd_wait();
    window(0, 0, SCREEN_W, SCREEN_H);
    for (int y = 0; y < SCREEN_H; y += STRIP) {
        canvas_t c = {.px = strip, .y0 = y, .h = STRIP};
        draw(ctx, &c);
        send(1, strip, SCREEN_W * STRIP * 2);
    }
}
