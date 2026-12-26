#include "buttons.h"
#include "board.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "input.h"
#include "keys.h"

static const gpio_num_t pins[KEYS_COUNT] = {
    PIN_BTN_A, PIN_BTN_B, PIN_BTN_SELECT, PIN_BTN_START,
    PIN_BTN_UP, PIN_BTN_DOWN, PIN_BTN_LEFT, PIN_BTN_RIGHT, PIN_BTN_MENU,
    PIN_BTN_L, PIN_BTN_R,
};

static void poll(void *arg)
{
    static keys_t keys;
    uint16_t raw = 0;
    for (int i = 0; i < KEYS_COUNT; i++)
        if (pins[i] >= 0 && !gpio_get_level(pins[i])) raw |= 1u << i;
    const uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    int event = keys_step(&keys, raw, now);
    input_set_buttons(keys_buttons(&keys, input_in_game(), now));
    if (event == KEYS_MENU) input_send_command(CMD_MENU);
    else if (event == KEYS_REBOOT) input_send_command(CMD_REBOOT);
}

void buttons_init(void)
{
    gpio_config_t io = {.mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    for (int i = 0; i < KEYS_COUNT; i++) if (pins[i] >= 0) io.pin_bit_mask |= 1ULL << pins[i];
    ESP_ERROR_CHECK(gpio_config(&io));
    static esp_timer_handle_t timer;
    const esp_timer_create_args_t args = {.callback = poll, .name = "buttons"};
    ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timer, 4000));   // каждые 4 мс
}
