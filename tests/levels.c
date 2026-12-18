// levels.c - one level: load it, play it with made-up input, and save a picture. One process per level (tests/levels.sh).
//   levels <wad> <dir> <episode> <map> <tics> [seed]   prints "E1M1 ok level 101, <hash of every picture and sound>"
//   levels <wad> <dir> d <demo> <tics>                 plays a demo the same way
#include "../port/fd.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char what[32];
static FILE *out;
static void fatal(const char *why) {
    fprintf(out, "%s FAILED: %s\n", what, why);
    fflush(out);
    _exit(1);
}

int main(int argc, char **argv) {
    if (argc < 6) return 2;
    char dir[512], *ep = argv[3], *map = argv[4];
    int tics = atoi(argv[5]);
    unsigned rnd = argc > 6 ? (unsigned)atoi(argv[6]) : 1;
    int is_demo = ep[0] == 'd';
    if (is_demo) snprintf(what, sizeof what, "%s", map); else snprintf(what, sizeof what, "E%sM%s", ep, map);
    snprintf(dir, sizeof dir, "%s/", argv[2]);
    out = fdopen(dup(1), "w");
    if (!freopen("/dev/null", "w", stdout)) return 2;
    fd_test_fatal = fatal;
    fd_start_args a = {argv[1], dir, argv[2], -1, 0};
    char *demo[] = {"-timedemo", map, "-nodraw"}, *warp[] = {"-skill", "4", "-warp", ep, map};
    demo[0] = "-playdemo";
    fd_test_begin(&a, is_demo ? 2 : 5, is_demo ? demo : warp);
    uint16_t held = 0;
    static uint8_t pix[64000], pal[768];
    static int16_t snd[1372 * 2];
    unsigned seq = 0;
    uint64_t h = 1469598103934665603ull, heard = h;
    int peak = 0, trace = getenv("FD_TRACE") != NULL;
    for (int t = 0; t < tics; t++) {
        if (!is_demo && t % 12 == 0) {
            rnd = rnd * 1103515245u + 12345u;
            unsigned r = rnd >> 8;
            held = (uint16_t)((r & 3 ? 0x10 : 0x40) | (r & 4 ? 0x20 : 0) | (r & 8 ? 0x80 : 0) | (r & 16 ? 0x4000 : 0) |
                              (r & 32 ? 0x8000 : 0) | (r & 64 ? 0x400 : 0) | (r & 128 ? 0x800 : 0) | ((r & 0xf00) == 0 ? 0x1000 : 0));
        }
        fd_test_tic(is_demo ? 0 : held, 0);
        fd_mix(snd, 1371);   // one tic of sound at 48 kHz
        fd_picture(pix, pal, &seq);
        for (int i = 0; i < 64000; i += 7) h = (h ^ pix[i]) * 1099511628211ull;
        for (int i = 0; i < 1371 * 2; i++) {
            int v = snd[i] < 0 ? -snd[i] : snd[i];
            if (v > peak) peak = v;
            if (i % 11 == 0) h = (h ^ (uint16_t)snd[i]) * 1099511628211ull;
            heard = (heard ^ (uint16_t)snd[i]) * 1099511628211ull;
        }
        if (trace) {   // FD_TRACE=1: the picture's and the sound's hash at every tic, to find where two runs part
            uint64_t a = 1469598103934665603ull, b = a;
            for (int i = 0; i < 64000; i++) a = (a ^ pix[i]) * 1099511628211ull;
            for (int i = 0; i < 1371 * 2; i++) b = (b ^ (uint16_t)snd[i]) * 1099511628211ull;
            fprintf(out, "%d %016llx %016llx\n", t, (unsigned long long)a, (unsigned long long)b);
        }
        if (t == (tics > 100 ? 100 : tics - 1)) {
            char name[600];
            snprintf(name, sizeof name, "%s/%s.ppm", argv[2], what);
            FILE *f = fopen(name, "wb");
            if (f) {
                fprintf(f, "P6 320 200 255\n");
                for (int i = 0; i < 64000; i++) fwrite(pal + pix[i] * 3, 1, 3, f);
                fclose(f);
            }
        }
    }
    // last: every sound and the final picture (the "state" two runs of a demo must agree on)
    uint64_t state = heard;
    for (int i = 0; i < 64000; i++) state = (state ^ pix[i]) * 1099511628211ull;
    fprintf(out, "%s ok level %d, sound peak %d, %016llx, state %016llx\n", what, fd_level(), peak, (unsigned long long)h, (unsigned long long)state);
    fclose(out);
    _exit(0);
}
