#pragma once
// Распиновка: ESP32-WROOM-32 + ILI9341
#define PIN_LCD_CS    15
#define PIN_LCD_RST    4
#define PIN_LCD_DC     2
#define PIN_LCD_MOSI  23
#define PIN_LCD_SCK   18
#define PIN_LCD_MISO  19
#define PIN_LCD_LED   21

#define LCD_SPI_HZ    (40 * 1000 * 1000)  // можно пробовать 80 МГц
// Ориентация и порядок цветов: 0x28 обычная, 0xE8 повёрнутая на 180°.
// Если красный и синий перепутаны — уберите бит 0x08.
#define LCD_MADCTL    0x28

#define WIFI_SSID     "SUP-ESP32"
#define WIFI_PASS     "12345678"
