// wads.h - the games FruitDoom can play: Freedoom: Phase 1 (inside the app) and WADs the player copied to wads/.
#pragma once
#include <stdint.h>

#define FD_MAX_WADS 16
typedef struct {
    char path[512];
    char file[64];     // its file name, also the name of its save folder
    char title[48];    // "Freedoom: Phase 1", "Doom II", or the file name
} fd_wad;

// Is it a game this engine can start? 1, or 0 with why (one sentence for the player)
int fd_wad_check(const char *path, char *why, int why_size, char *title, int title_size);
// The games in dir (*.wad, checked), the bundled one first. Returns how many.
int fd_wad_list(const char *dir, fd_wad *out, int max);
// Unpack the bundled Freedoom into dir once (and again if it is damaged). 0, or -1 with why
int fd_wad_unpack(const char *dir, const uint8_t *packed, int packed_size, int size, const char *sha256, char *why, int why_size);
// Its title picture (TITLEPIC) as 320 x 200 RGB. 1: drawn
int fd_wad_title(const char *path, uint8_t *rgb);
int fd_mkdirs(const char *path);   // every folder in path ("a/b/c/"); 0

// Lumps by name, for the app's own Doom-looking screens (port/look.c)
typedef struct fd_wad_file fd_wad_file;
fd_wad_file *fd_wad_open(const char *path);
uint8_t *fd_wad_read(fd_wad_file *w, const char *name, uint32_t *len);   // malloc'd (free it), NULL: none
void fd_wad_close(fd_wad_file *w);
