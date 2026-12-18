// mixer.c - Doom's sound channels and its music as one 48 kHz stereo stream. FruitDoom, GPL-3.0-or-later.
#include "fd.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "../engine/doomtype.h"
#include "../engine/i_sound.h"
#include "../engine/w_wad.h"
#include "../engine/z_zone.h"
#include "../engine/deh_str.h"

#define CHANNELS 16
#define RATE 48000

static pthread_mutex_t lock;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static void make_lock(void) {   // recursive: the music's callbacks set new callbacks
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&lock, &a);
    pthread_mutexattr_destroy(&a);
}
void fd_sound_lock(void) { pthread_once(&once, make_lock); pthread_mutex_lock(&lock); }
void fd_sound_unlock(void) { pthread_mutex_unlock(&lock); }

typedef struct { const uint8_t *data; uint32_t len, rate; } sample;   // 8 bit, unsigned, mono
static struct { sample s; uint64_t at; uint32_t step; int left, right; } ch[CHANNELS];   // at, step: 16.16 samples
static boolean prefix;

// The sample in a sound lump: format 3, its rate, its length, then 16 bytes of padding on either side
static sample *load(sfxinfo_t *sfx) {
    if (sfx->driver_data) return sfx->driver_data;
    int n = W_LumpLength(sfx->lumpnum);
    const uint8_t *d = W_CacheLumpNum(sfx->lumpnum, PU_STATIC);
    sample *s = calloc(1, sizeof *s);
    if (s && n >= 8 && d[0] == 3 && d[1] == 0) {
        uint32_t rate = (uint32_t)(d[2] | d[3] << 8), len = d[4] | (uint32_t)d[5] << 8 | (uint32_t)d[6] << 16 | (uint32_t)d[7] << 24;
        if (rate && len <= (uint32_t)n - 8 && len > 48) {
            uint8_t *copy = malloc(len - 32);
            if (copy) {
                memcpy(copy, d + 24, len - 32);
                *s = (sample){copy, len - 32, rate};
            }
        }
    }
    W_ReleaseLumpNum(sfx->lumpnum);
    sfx->driver_data = s;   // kept for good: all of them together are a few MB
    return s;
}

static boolean sfx_init(boolean use_prefix) { prefix = use_prefix; return true; }
static void sfx_shutdown(void) {}
static int sfx_lump(sfxinfo_t *sfx) {
    char name[9];
    if (sfx->link) sfx = sfx->link;
    snprintf(name, sizeof name, "%s%s", prefix ? "ds" : "", DEH_String(sfx->name));
    return W_CheckNumForName(name) >= 0 ? W_GetNumForName(name) : W_CheckNumForName("dspistol");   // (a WAD without it: the pistol)
}
static void sfx_update(void) {}
static void sfx_params(int c, int vol, int sep) {
    if (c < 0 || c >= CHANNELS) return;
    fd_sound_lock();
    ch[c].left = (254 - sep) * vol / 127;
    ch[c].right = sep * vol / 127;
    fd_sound_unlock();
}
static int sfx_start(sfxinfo_t *sfx, int c, int vol, int sep) {
    if (c < 0 || c >= CHANNELS || sfx->lumpnum < 0) return -1;
    sample *s = load(sfx);
    if (!s || !s->len) return -1;
    fd_sound_lock();
    ch[c].s = *s;
    ch[c].at = 0;
    ch[c].step = (uint32_t)(((uint64_t)s->rate << 16) / RATE);
    fd_sound_unlock();
    sfx_params(c, vol, sep);
    return c;
}
static void sfx_stop(int c) {
    if (c < 0 || c >= CHANNELS) return;
    fd_sound_lock();
    ch[c].s.len = 0;
    fd_sound_unlock();
}
static boolean sfx_playing(int c) {
    if (c < 0 || c >= CHANNELS) return false;
    fd_sound_lock();
    boolean on = ch[c].s.len != 0;
    fd_sound_unlock();
    return on;
}
static snddevice_t devices[] = {SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS, SNDDEVICE_WAVEBLASTER, SNDDEVICE_SOUNDCANVAS, SNDDEVICE_AWE32};
sound_module_t DG_sound_module = {devices, arrlen(devices), sfx_init, sfx_shutdown, sfx_lump, sfx_update, sfx_params, sfx_start, sfx_stop, sfx_playing, NULL};

// Loud sums are bent instead of cut: straight up to 3/4 of full scale, then ever flatter, never over it
static inline int16_t soft(int v) {
    const int knee = 24576, room = 32767 - knee;
    int a = v < 0 ? -v : v;
    if (a > knee) a = knee + (int)((int64_t)(a - knee) * room / (a - knee + room));
    return (int16_t)(v < 0 ? -a : a);
}
void fd_mix(int16_t *out, int n) {
    int16_t music[512 * 2];
    while (n > 0) {
        int k = n > 512 ? 512 : n;
        fd_sound_lock();
        fd_opl_render(music, k);
        for (int i = 0; i < k; i++) {
            int l = music[i * 2], r = music[i * 2 + 1];
            for (int c = 0; c < CHANNELS; c++) {
                if (!ch[c].s.len) continue;
                uint32_t p = (uint32_t)(ch[c].at >> 16);
                if (p >= ch[c].s.len) { ch[c].s.len = 0; continue; }
                int a = ch[c].s.data[p] - 128, b = p + 1 < ch[c].s.len ? ch[c].s.data[p + 1] - 128 : a;
                int v = a * 256 + (b - a) * (int)(ch[c].at >> 8 & 255);
                l += v * ch[c].left / 254;
                r += v * ch[c].right / 254;
                ch[c].at += ch[c].step;
            }
            out[i * 2] = soft(l * 3 / 4);
            out[i * 2 + 1] = soft(r * 3 / 4);
        }
        fd_sound_unlock();
        out += k * 2;
        n -= k;
    }
}
