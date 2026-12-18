// saves.c - is a saved game whole? FruitDoom, GPL-3.0-or-later.
// A save starts with its name (24 bytes) and "version 109" (16), and ends with the byte 0x1d.
#include "fd.h"
#include <stdio.h>
#include <string.h>

static int check(const char *path, int version, char *name, int size) {
    char head[40], want[16];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int ok = fread(head, 1, sizeof head, f) == sizeof head && !fseek(f, -1, SEEK_END) && ftell(f) > 500 && fgetc(f) == 0x1d;
    fclose(f);
    if (!ok || memcmp(head + 24, "version ", 8)) return 0;
    if (version) {
        memset(want, 0, sizeof want);
        snprintf(want, sizeof want, "version %i", version);
        if (memcmp(head + 24, want, sizeof want)) return 0;
    }
    if (name) snprintf(name, (size_t)size, "%.23s", head);
    return 1;
}
int fd_save_ok(const char *path, int version) { return check(path, version, NULL, 0); }
int fd_save_name(const char *path, char *out, int size) { return check(path, 0, out, size); }
