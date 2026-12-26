#include "input.h"
#include <stdatomic.h>
#include "esp_timer.h"

static atomic_uint held, latched, stamp_ms;

static atomic_int command;
static atomic_uint buttons;
static atomic_bool in_game;

void input_set_game(bool on) { atomic_store(&in_game, on); }
bool input_in_game(void) { return atomic_load(&in_game); }

void input_send_command(int cmd) { atomic_store(&command, cmd); }
int input_command(void) { return atomic_exchange(&command, CMD_NONE); }

static unsigned now_ms(void) { return (unsigned)(esp_timer_get_time() / 1000); }

void input_set(uint8_t state)
{
    atomic_store(&held, state);
    atomic_fetch_or(&latched, state);   // короткое касание не потеряется
    atomic_store(&stamp_ms, now_ms());
}

void input_set_buttons(uint8_t state)
{
    unsigned before = atomic_exchange(&buttons, state);
    atomic_fetch_or(&latched, state & ~before);   // только новые нажатия
}

uint8_t input_get(void)
{
    // пульт пропал (Wi-Fi, заблокированный телефон) — отпускаем кнопки
    if (now_ms() - atomic_load(&stamp_ms) > 1000) atomic_store(&held, 0);
    return (uint8_t)(atomic_load(&held) | atomic_load(&buttons) | atomic_exchange(&latched, 0));
}
