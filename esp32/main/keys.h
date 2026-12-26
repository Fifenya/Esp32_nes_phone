#pragma once
// Логика физических кнопок без обращения к железу (проверяется на компьютере)
#include <stdbool.h>
#include <stdint.h>
#include "input.h"

#define KEYS_COUNT 11             // 0..7 как биты в input.h, 8 — «Меню», 9 и 10 — курки
#define KEY_MENU (1u << 8)
#define KEY_L    (1u << 9)
#define KEY_R    (1u << 10)
#define KEYS_TURBO_MS 33          // половина периода турбо (около 15 нажатий в секунду)
#define KEYS_DEBOUNCE_MS 15
#define KEYS_REBOOT_HOLD_MS 1500

enum { KEYS_NONE, KEYS_MENU, KEYS_REBOOT };

typedef struct {
    uint16_t state;               // подавленный дребезг
    uint32_t changed[KEYS_COUNT];
    uint32_t menu_since;
    bool rebooted;
} keys_t;

// raw — нажатые сейчас кнопки. Нажатие принимается сразу, затем 15 мс
// изменения игнорируются. «Меню»: короткое нажатие срабатывает при отпускании,
// удержание 1,5 с — перезагрузка.
static inline int keys_step(keys_t *k, uint16_t raw, uint32_t now_ms)
{
    int event = KEYS_NONE;
    for (int i = 0; i < KEYS_COUNT; i++) {
        const uint16_t bit = 1u << i;
        if (!((raw ^ k->state) & bit) || now_ms - k->changed[i] < KEYS_DEBOUNCE_MS) continue;
        k->state ^= bit;
        k->changed[i] = now_ms;
        if (bit == KEY_MENU) {
            if (k->state & bit) {
                k->menu_since = now_ms;
                k->rebooted = false;
            } else if (!k->rebooted) {
                event = KEYS_MENU;
            }
        }
    }
    if ((k->state & KEY_MENU) && !k->rebooted && now_ms - k->menu_since >= KEYS_REBOOT_HOLD_MS) {
        k->rebooted = true;
        event = KEYS_REBOOT;
    }
    return event;
}

// Кнопки для игры или меню. Курки: в игре L — турбо B, R — турбо A;
// в меню листают список по страницам (как «влево» и «вправо»).
static inline uint8_t keys_buttons(const keys_t *k, bool in_game, uint32_t now_ms)
{
    uint8_t out = (uint8_t)k->state;
    if (!in_game) {
        if (k->state & KEY_L) out |= BTN_LEFT;
        if (k->state & KEY_R) out |= BTN_RIGHT;
    } else if ((now_ms / KEYS_TURBO_MS) % 2 == 0) {
        if (k->state & KEY_L) out |= BTN_B;
        if (k->state & KEY_R) out |= BTN_A;
    }
    return out;
}
