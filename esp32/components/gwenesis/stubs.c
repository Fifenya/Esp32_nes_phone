// FIFENYA: сохранение состояния (save state) не используется — пустые функции для ядра
#include <stddef.h>
#include "gwenesis_savestate.h"

SaveState *saveGwenesisStateOpenForRead(const char *f) { return NULL; }
SaveState *saveGwenesisStateOpenForWrite(const char *f) { return NULL; }
int saveGwenesisStateGet(SaveState *s, const char *t) { return 0; }
void saveGwenesisStateSet(SaveState *s, const char *t, int v) {}
void saveGwenesisStateGetBuffer(SaveState *s, const char *t, void *b, int n) {}
void saveGwenesisStateSetBuffer(SaveState *s, const char *t, void *b, int n) {}
void gwenesis_io_get_buttons(void) {}
