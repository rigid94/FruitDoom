// wads.c - finds, checks and unpacks the games. FruitDoom, GPL-3.0-or-later.
// A WAD starts with "IWAD", its lump count and where its directory is; the directory lists 16 bytes per lump (offset,
// size, 8-byte name). Only whole IWADs with the lumps the engine needs are offered, so a bad file is a message, never
// a crash inside the engine.
#include "wads.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "sha256.h"
#define STBI_ONLY_PNG   // (only its zlib reader is used)
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STB_IMAGE_IMPLEMENTATION
#include "../vendor/stb_image.h"

#define BUNDLED "freedoom1.wad"

static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

typedef struct { uint32_t at, size; char name[9]; } lump;
// The directory, or NULL (why says what is wrong)
static lump *read_dir(FILE *f, int *n, long *file_size, char *why, int why_size) {
    uint8_t head[12];
    *n = 0;
    if (fseek(f, 0, SEEK_END) || (*file_size = ftell(f)) < 12 || fseek(f, 0, SEEK_SET) || fread(head, 1, 12, f) != 12) {
        snprintf(why, (size_t)why_size, "The file is too short to be a WAD.");
        return NULL;
    }
    if (!memcmp(head, "PWAD", 4)) {
        snprintf(why, (size_t)why_size, "This is an add-on (PWAD), not a whole game. FruitDoom plays whole games (IWADs) for now.");
        return NULL;
    }
    uint32_t count = le32(head + 4), at = le32(head + 8);
    if (memcmp(head, "IWAD", 4) || count == 0 || count > 65536 || (uint64_t)at + (uint64_t)count * 16 > (uint64_t)*file_size) {
        snprintf(why, (size_t)why_size, "The file is not a WAD, or it was cut off while copying.");
        return NULL;
    }
    lump *l = calloc(count, sizeof *l);
    uint8_t *raw = malloc((size_t)count * 16);
    if (!l || !raw || fseek(f, (long)at, SEEK_SET) || fread(raw, 16, count, f) != count) {
        free(l); free(raw);
        snprintf(why, (size_t)why_size, "The WAD could not be read.");
        return NULL;
    }
    for (uint32_t i = 0; i < count; i++) {
        l[i].at = le32(raw + i * 16);
        l[i].size = le32(raw + i * 16 + 4);
        memcpy(l[i].name, raw + i * 16 + 8, 8);
        if ((uint64_t)l[i].at + l[i].size > (uint64_t)*file_size) {
            free(l); free(raw);
            snprintf(why, (size_t)why_size, "The WAD was cut off while copying (a lump runs past its end).");
            return NULL;
        }
    }
    free(raw);
    *n = (int)count;
    return l;
}
static int find(const lump *l, int n, const char *name) {
    for (int i = n - 1; i >= 0; i--)
        if (!strncasecmp(l[i].name, name, 8)) return i;
    return -1;
}

int fd_wad_check(const char *path, char *why, int why_size, char *title, int title_size) {
    char dummy[8];
    if (!why) { why = dummy; why_size = sizeof dummy; }
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(why, (size_t)why_size, "The file could not be opened."); return 0; }
    int n;
    long size;
    lump *l = read_dir(f, &n, &size, why, why_size);
    fclose(f);
    if (!l) return 0;
    static const char *const need[] = {"PLAYPAL", "COLORMAP", "PNAMES", "TEXTURE1"};
    for (int i = 0; i < 4; i++)
        if (find(l, n, need[i]) < 0) {
            snprintf(why, (size_t)why_size, "The WAD has no %s lump, so it is not a game this engine can start.", need[i]);
            free(l);
            return 0;
        }
    int doom2 = find(l, n, "MAP01") >= 0, doom1 = find(l, n, "E1M1") >= 0;
    if (!doom1 && !doom2) {
        snprintf(why, (size_t)why_size, "The WAD has no first level (E1M1 or MAP01).");
        free(l);
        return 0;
    }
    if (title) {
        const char *base = strrchr(path, '/');
        base = base ? base + 1 : path;
        static const struct { const char *file, *title; } known[] = {
            {"freedoom1.wad", "Freedoom: Phase 1"}, {"freedoom2.wad", "Freedoom: Phase 2"}, {"doom.wad", "Doom"},
            {"doom1.wad", "Doom (shareware)"}, {"doom2.wad", "Doom II"}, {"plutonia.wad", "Final Doom: Plutonia"},
            {"tnt.wad", "Final Doom: TNT"}, {"freedm.wad", "FreeDM"}, {"chex.wad", "Chex Quest"}, {"hacx.wad", "HACX"}};
        snprintf(title, (size_t)title_size, "%s", base);
        for (size_t i = 0; i < sizeof known / sizeof *known; i++)
            if (!strcasecmp(base, known[i].file)) snprintf(title, (size_t)title_size, "%s", known[i].title);
    }
    free(l);
    return 1;
}

static int by_title(const void *a, const void *b) {
    const fd_wad *x = a, *y = b;
    int bx = !strcasecmp(x->file, BUNDLED), by = !strcasecmp(y->file, BUNDLED);
    return bx != by ? by - bx : strcasecmp(x->title, y->title);
}
int fd_wad_list(const char *dir, fd_wad *out, int max) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    int n = 0;
    struct dirent *e;
    while (n < max && (e = readdir(d))) {
        size_t len = strlen(e->d_name);
        if (len < 5 || len >= sizeof out->file || strcasecmp(e->d_name + len - 4, ".wad")) continue;
        fd_wad *w = &out[n];
        snprintf(w->path, sizeof w->path, "%s/%s", dir, e->d_name);
        snprintf(w->file, sizeof w->file, "%s", e->d_name);
        if (fd_wad_check(w->path, NULL, 0, w->title, sizeof w->title)) n++;
    }
    closedir(d);
    qsort(out, (size_t)n, sizeof *out, by_title);
    return n;
}

int fd_mkdirs(const char *path) {
    char p[512];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/') { *s = 0; mkdir(p, 0777); *s = '/'; }
    mkdir(p, 0777);
    return 0;
}

static int file_sha256(const char *path, long size, const char *want) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    struct sha256 s;
    sha256_init(&s);
    static uint8_t buf[1 << 16];
    long total = 0;
    size_t got;
    while ((got = fread(buf, 1, sizeof buf, f)) > 0) { sha256_update(&s, buf, got); total += (long)got; }
    fclose(f);
    char hex[65];
    sha256_hex(&s, hex);
    return total == size && !strcmp(hex, want);
}
int fd_wad_unpack(const char *dir, const uint8_t *packed, int packed_size, int size, const char *sha256, char *why, int why_size) {
    char path[600], tmp[620];
    fd_mkdirs(dir);
    snprintf(path, sizeof path, "%s/%s", dir, BUNDLED);
    snprintf(tmp, sizeof tmp, "%s.part", path);
    struct stat st;
    if (!stat(path, &st) && st.st_size == size && file_sha256(path, size, sha256)) return 0;
    int got = 0;
    char *wad = stbi_zlib_decode_malloc_guesssize_headerflag((const char *)packed, packed_size, size, &got, 1);
    if (!wad || got != size) {
        free(wad);
        snprintf(why, (size_t)why_size, "Freedoom could not be unpacked (the app is damaged: install it again).");
        return -1;
    }
    FILE *f = fopen(tmp, "wb");
    int ok = f && fwrite(wad, 1, (size_t)size, f) == (size_t)size;
    if (f && fclose(f)) ok = 0;
    free(wad);
    if (!ok || !file_sha256(tmp, size, sha256) || rename(tmp, path)) {
        remove(tmp);
        snprintf(why, (size_t)why_size, "Freedoom could not be written to %s (%s). Is the console's storage full?", dir, strerror(errno));
        return -1;
    }
    return 0;
}

// The title picture: a patch (width, height, offsets, then a column table; each column runs of palette indexes)
int fd_wad_title(const char *path, uint8_t *rgb) {
    char why[8];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int n, ok = 0;
    long size;
    lump *l = read_dir(f, &n, &size, why, sizeof why);
    int t = l ? find(l, n, "TITLEPIC") : -1, p = l ? find(l, n, "PLAYPAL") : -1;
    uint8_t *pic = NULL, pal[768];
    if (t >= 0 && p >= 0 && l[p].size >= 768 && l[t].size >= 8 && l[t].size < (1 << 20) && (pic = malloc(l[t].size)) &&
        !fseek(f, (long)l[p].at, SEEK_SET) && fread(pal, 1, 768, f) == 768 &&
        !fseek(f, (long)l[t].at, SEEK_SET) && fread(pic, 1, l[t].size, f) == l[t].size) {
        uint32_t len = l[t].size;
        int w = pic[0] | pic[1] << 8, h = pic[2] | pic[3] << 8;
        if (w > 0 && w <= 320 && h > 0 && h <= 200 && 8 + (uint32_t)w * 4 <= len) {
            memset(rgb, 0, 320 * 200 * 3);
            for (int x = 0; x < w; x++) {
                uint32_t at = le32(pic + 8 + x * 4);
                while (at < len && pic[at] != 0xff) {
                    if (at + 3 > len) break;
                    int top = pic[at], count = pic[at + 1];
                    if (at + 3 + (uint32_t)count > len) break;
                    for (int y = 0; y < count; y++)
                        if (top + y < 200) memcpy(rgb + ((top + y) * 320 + x) * 3, pal + pic[at + 3 + y] * 3, 3);
                    at += (uint32_t)count + 4;
                }
            }
            ok = 1;
        }
    }
    free(pic);
    free(l);
    if (f) fclose(f);
    return ok;
}

struct fd_wad_file { FILE *f; lump *l; int n; };
fd_wad_file *fd_wad_open(const char *path) {
    char why[8];
    long size;
    fd_wad_file *w = calloc(1, sizeof *w);
    if (!w || !(w->f = fopen(path, "rb")) || !(w->l = read_dir(w->f, &w->n, &size, why, sizeof why))) { fd_wad_close(w); return NULL; }
    return w;
}
uint8_t *fd_wad_read(fd_wad_file *w, const char *name, uint32_t *len) {
    int i = w ? find(w->l, w->n, name) : -1;
    if (i < 0 || w->l[i].size > (1u << 22)) return NULL;
    uint8_t *d = malloc(w->l[i].size + 1);
    if (!d || fseek(w->f, (long)w->l[i].at, SEEK_SET) || fread(d, 1, w->l[i].size, w->f) != w->l[i].size) { free(d); return NULL; }
    *len = w->l[i].size;
    return d;
}
void fd_wad_close(fd_wad_file *w) {
    if (!w) return;
    if (w->f) fclose(w->f);
    free(w->l);
    free(w);
}
