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

static void IRAM_ATTR set_dc(spi_transaction_t *t)
{
    gpio_set_level(PIN_LCD_DC, (int)t->user);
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

void lcd_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << PIN_LCD_DC | 1ULL << PIN_LCD_RST | 1ULL << PIN_LCD_LED,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    gpio_set_level(PIN_LCD_LED, 1);

    spi_bus_config_t bus = {
        .mosi_io_num = PIN_LCD_MOSI, .miso_io_num = PIN_LCD_MISO, .sclk_io_num = PIN_LCD_SCK,
        .quadwp_io_num = -1, .quadhd_io_num = -1,
        .max_transfer_sz = SCREEN_W * STRIP * 2,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO));
    spi_device_interface_config_t dev = {
        .clock_speed_hz = LCD_SPI_HZ, .mode = 0, .spics_io_num = PIN_LCD_CS,
        .queue_size = 1, .pre_cb = set_dc, .flags = SPI_DEVICE_NO_DUMMY,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI3_HOST, &dev, &spi));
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
    cmd(0x2A, (const uint8_t[]){0, 0, (SCREEN_W - 1) >> 8, (SCREEN_W - 1) & 0xFF}, 4);
    cmd(0x2B, (const uint8_t[]){0, 0, 0, SCREEN_H - 1}, 4);
    cmd(0x2C, NULL, 0);
    for (int y = 0; y < SCREEN_H; y += STRIP) {
        canvas_t c = {.px = strip, .y0 = y, .h = STRIP};
        draw(ctx, &c);
        send(1, strip, SCREEN_W * STRIP * 2);
    }
}
