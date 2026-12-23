#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ROM_NAME_MAX 56   // вместе с нулём; SPIFFS добавляет "/"

typedef struct {
    char format[20];
    int mapper;          // -1, если неприменимо
    unsigned prg_kb, chr_kb;
    unsigned size;
} rom_info_t;

// Расширение .nes .unf .fds .sms .gg .sg
bool rom_supported_name(const char *name);
// Безопасное имя файла: только ASCII, без путей. false — расширение не подходит
bool rom_clean_name(const char *in, char out[ROM_NAME_MAX]);
void rom_parse(const char *name, const uint8_t *head, size_t head_len, unsigned file_size, rom_info_t *out);
