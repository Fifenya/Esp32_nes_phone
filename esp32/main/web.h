#pragma once
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define STORAGE "/roms"

extern atomic_bool web_files_changed;
void web_start(void);   // точка доступа + HTTP + WebSocket
bool web_audio_wanted(void);                          // на странице включён звук
void web_audio_send(const uint8_t *pcm, size_t len);  // не блокирует; при перегрузке порция теряется
