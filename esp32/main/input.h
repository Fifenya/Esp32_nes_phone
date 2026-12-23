#pragma once
#include <stdint.h>

// Порядок битов как у геймпада NES
enum { BTN_A = 1, BTN_B = 2, BTN_SELECT = 4, BTN_START = 8,
       BTN_UP = 16, BTN_DOWN = 32, BTN_LEFT = 64, BTN_RIGHT = 128 };

// Разовые команды из веб-пульта
enum { CMD_NONE, CMD_RESET, CMD_MENU };
void input_send_command(int cmd);
int input_command(void);         // забрать команду (CMD_NONE, если нет)

void input_set(uint8_t state);   // из веб-пульта; позже и из физических кнопок
uint8_t input_get(void);         // удерживаемые + нажатые с прошлого вызова
