#pragma once
#include <stdatomic.h>

#define STORAGE "/roms"

extern atomic_bool web_files_changed;
void web_start(void);   // точка доступа + HTTP + WebSocket
