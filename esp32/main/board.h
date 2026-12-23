#pragma once
// Распиновка: ESP32-WROOM-32 + ILI9341
#define PIN_LCD_CS    15
#define PIN_LCD_RST    4
#define PIN_LCD_DC     2
#define PIN_LCD_MOSI  23
#define PIN_LCD_SCK   18
#define PIN_LCD_MISO  19
#define PIN_LCD_LED   21

#define LCD_SPI_HZ    (40 * 1000 * 1000)  // на 80 МГц этот дисплей рвёт картинку
// Ориентация: 0x20 обычная, 0xE0 повёрнутая на 180°. Бит 0x08 (порядок BGR)
// добавляется из меню: у разных партий ILI9341 он разный.
#define LCD_MADCTL    0x20

#define CONSOLE_NAME  "FIFENYA"   // название на экране и в Wi-Fi (до 9 символов)
#define WIFI_SSID     CONSOLE_NAME
#define WIFI_PASS     "12345678"
