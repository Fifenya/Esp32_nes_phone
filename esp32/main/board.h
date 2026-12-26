#pragma once
// Две платы: ESP32-WROOM-32 (прежняя) и ESP32-S3-DevKitC-1 N16R8 (новая).
// Выбираются целью сборки (idf.py set-target / IDF_TARGET).
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

#define LCD_SPI_HZ    (40 * 1000 * 1000)  // на 80 МГц дисплей первой платы рвёт картинку
// Ориентация: 0x20 обычная, 0xE0 повёрнутая на 180°. Бит 0x08 (порядок BGR)
// добавляется из меню: у разных партий ILI9341 он разный.
#define LCD_MADCTL    0x20

#define CONSOLE_NAME  "FIFENYA"   // название на экране и в Wi-Fi (до 9 символов)
#define WIFI_SSID     CONSOLE_NAME
#define WIFI_PASS     "12345678"

// Кнопки: пин — кнопка — GND. «Меню»: коротко — меню, 1,5 с — перезагрузка

#ifdef CONFIG_IDF_TARGET_ESP32S3
// ---- ESP32-S3-DevKitC-1 N16R8 ----
// Нельзя занимать: 26-37 (флеш и PSRAM), 19/20 (USB), 0/3/45/46 (загрузка), 43/44 (UART)
#define LCD_HOST      SPI2_HOST
#define PIN_LCD_CS    10
#define PIN_LCD_MOSI  11
#define PIN_LCD_SCK   12
#define PIN_LCD_MISO  13
#define PIN_LCD_DC     9
#define PIN_LCD_RST    8
#define PIN_LCD_LED    7
#define PIN_TOUCH_CS  38   // тач пока не поддержан: держим CS высоким
#define PIN_SD_CS     39   // SD пока не поддержана (39 CS, 40 MOSI, 41 SCK, 42 MISO)
// MAX98357A
#define PIN_I2S_BCLK  15
#define PIN_I2S_LRC   16
#define PIN_I2S_DIN   17
#define SPEAKER_LABEL "SPEAKER (I2S)"
#define SPEAKER_DEFAULT true

#define PIN_BTN_UP     1
#define PIN_BTN_DOWN   2
#define PIN_BTN_LEFT   5
#define PIN_BTN_RIGHT  6
#define PIN_BTN_A     14
#define PIN_BTN_B     18
#define PIN_BTN_SELECT 21
#define PIN_BTN_START 47
#define PIN_BTN_MENU  48
#define PIN_BTN_L      3   // курки под указательные пальцы (если есть на плате)
#define PIN_BTN_R     46
// GPIO4 оставлен для измерения заряда аккумулятора

#else
// ---- ESP32-WROOM-32 ----
#define LCD_HOST      SPI3_HOST
#define PIN_LCD_CS    15
#define PIN_LCD_RST    4
#define PIN_LCD_DC     2
#define PIN_LCD_MOSI  23
#define PIN_LCD_SCK   18
#define PIN_LCD_MISO  19
#define PIN_LCD_LED   21
// динамик: GPIO26 (ЦАП), только через резистор или усилитель
#define SPEAKER_LABEL "SPEAKER (GPIO26)"
#define SPEAKER_DEFAULT false

#define PIN_BTN_UP     32
#define PIN_BTN_DOWN   33
#define PIN_BTN_LEFT   25
#define PIN_BTN_RIGHT  27
#define PIN_BTN_A      13
#define PIN_BTN_B      14
#define PIN_BTN_SELECT 16
#define PIN_BTN_START  17
#define PIN_BTN_MENU   22
#define PIN_BTN_L      -1   // свободных выводов под курки нет
#define PIN_BTN_R      -1
// GPIO5 оставлен под CS будущей SD-карты
#endif
