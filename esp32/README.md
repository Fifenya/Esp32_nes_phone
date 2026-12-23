# SUP ESP32

Прошивка приставки: ESP32-WROOM-32 (4 МБ) + ILI9341.

## Прошивка (Flash Download Tool)
1. GitHub → Actions → **firmware** → последний запуск → артефакт `sup_esp32` (нужен вход в GitHub), распаковать.
2. ChipType: ESP32. Первая строка: `sup_esp32_full.bin`, адрес `0x0`, галочка.
3. SPI SPEED 40MHz, SPI MODE DIO, выбрать COM, START.

## Использование
Подключиться к Wi-Fi `SUP-ESP32` (пароль `12345678`), открыть http://192.168.4.1.
Клавиатура: стрелки, X = A, Z = B, Enter = Start, правый Shift = Select.

## Распиновка
CS 15, RST 4, DC 2, MOSI 23, SCK 18, MISO 19, LED 21 (см. `main/board.h`).

## Игры
NES `.nes` (iNES / NES 2.0), мапперы 0, 1, 2, 3, 4, 7, 11, 34 (BNROM), 66, 71, 87, 94, 140, 180, 206.
Звука пока нет. Выход: удерживать Select+Start 1 секунду — тогда же пишется сохранение.
Слева вверху: кадры эмуляции и нарисованные кадры за секунду.

## Ещё не сделано
FDS, UNIF, Master System, Game Gear, звук, SD-карта, физические кнопки.
