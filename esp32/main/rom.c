#include "rom.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static const char *ext_of(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot ? dot + 1 : "";
}

bool rom_supported_name(const char *name)
{
    static const char *ok[] = {"nes", "unf", "fds", "sms", "gg", "sg", "gen", "md"};
    for (size_t i = 0; i < sizeof(ok) / sizeof(ok[0]); i++)
        if (!strcasecmp(ext_of(name), ok[i])) return true;
    return false;
}

bool rom_clean_name(const char *in, char out[ROM_NAME_MAX])
{
    if (!rom_supported_name(in)) return false;
    const char *ext = ext_of(in);
    size_t room = ROM_NAME_MAX - 1 - strlen(ext) - 1;
    size_t stem = (size_t)(ext - 1 - in), n = 0;
    for (size_t i = 0; i < stem && n < room; i++) {
        unsigned char c = (unsigned char)in[i];
        bool ok = c < 128 && (isalnum(c) || strchr(" -_()[]!.,'+&", c)) && c;
        if (ok) out[n++] = (char)c;
        else if (!n || out[n - 1] != '_') out[n++] = '_';
    }
    if (!n) out[n++] = '_';
    snprintf(out + n, ROM_NAME_MAX - n, ".%s", ext);
    return true;
}

void rom_parse(const char *name, const uint8_t *h, size_t len, unsigned size, rom_info_t *r)
{
    memset(r, 0, sizeof(*r));
    r->mapper = -1;
    r->size = size;
    const char *ext = ext_of(name);
    if (len >= 16 && !memcmp(h, "NES\x1a", 4)) {
        bool v2 = (h[7] & 0x0C) == 0x08;
        unsigned prg = h[4], chr = h[5];
        r->mapper = (h[6] >> 4) | (h[7] & 0xF0);
        if (v2) {
            r->mapper |= (h[8] & 0x0F) << 8;
            prg |= (h[9] & 0x0F) << 8;
            chr |= (h[9] & 0xF0) << 4;
        } else if (h[12] | h[13] | h[14] | h[15]) {
            r->mapper &= 0x0F;   // мусор в заголовке старых дампов ("DiskDude!")
        }
        r->prg_kb = prg * 16;
        r->chr_kb = chr * 8;
        strcpy(r->format, v2 ? "NES 2.0" : "INES");
    } else if (!strcasecmp(ext, "fds")) {
        strcpy(r->format, "FAMICOM DISK");
    } else if (!strcasecmp(ext, "unf") && len >= 4 && !memcmp(h, "UNIF", 4)) {
        strcpy(r->format, "UNIF");
    } else if (!strcasecmp(ext, "sms")) {
        strcpy(r->format, "MASTER SYSTEM");
    } else if (!strcasecmp(ext, "sg")) {
        strcpy(r->format, "SG-1000");
    } else if (!strcasecmp(ext, "gen") || !strcasecmp(ext, "md")) {
        strcpy(r->format, "MEGA DRIVE");
    } else if (!strcasecmp(ext, "gg")) {
        strcpy(r->format, "GAME GEAR");
    } else {
        strcpy(r->format, "UNKNOWN");
    }
}
