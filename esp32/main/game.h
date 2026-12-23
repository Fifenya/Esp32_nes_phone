#pragma once
#include <stdbool.h>
#include <stddef.h>

// Запускает ROM и возвращается после выхода из игры.
// false — запустить не удалось, причина в msg.
bool game_run(const char *name, bool fast_spi, char *msg, size_t cap);
