// engine.c - runs the Doom engine for the phone: its thread, clock, picture, keys and errors. FruitDoom,
// GPL-3.0-or-later. The engine is doomgeneric (engine/), with FruitDoom's own versions of its i_input.c and i_video.c
// here (their small helpers follow Chocolate Doom's, GPL-2.0-or-later, Copyright (C) 1993-1996 Id Software, Inc.,
// (C) 2005-2014 Simon Howard).
#include "fd.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "../engine/doomgeneric.h"
#include "../engine/doomkeys.h"
#include "../engine/doomtype.h"
#include "../engine/d_event.h"
#include "../engine/i_video.h"
#include "../engine/i_system.h"
#include "../engine/m_config.h"
#include "../engine/m_controls.h"
#include "../engine/v_video.h"
#include "../engine/z_zone.h"

extern const byte gammatable[5][256];

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int state = FD_OFF, want_run, stopping, leave, has_game, open_next;
static char error_text[512], note_text[128];
static char *args[16];
static int n_args;
char *fd_config_dir, *fd_save_dir;

static uint16_t pad_held, pad_pressed;
static int swapped, always_run = 1;

static uint8_t pic[SCREENWIDTH * SCREENHEIGHT], pic_pal[768];
static unsigned pic_seq;

// ---- the clock: real time without the time spent stopped; in a test, time only moves when the engine sleeps
static int testing;
static uint32_t test_ms = 1000;
static double stopped_for, stopped_at;
void (*fd_test_fatal)(const char *why);

static double mono(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
uint32_t DG_GetTicksMs(void) {
    static double first;
    if (testing) return test_ms;
    double t = mono() - stopped_for;
    if (first == 0) first = t - 1;
    return (uint32_t)((t - first) * 1000);
}
void DG_SleepMs(uint32_t ms) {
    if (testing) test_ms += ms; else usleep(ms * 1000);
}

// ---- keys
static void post_key(void *arg, int down, int key) {
    (void)arg;
    event_t ev = {down ? ev_keydown : ev_keyup, key, down && key < 0x80 ? key : 0, 0};
    D_PostEvent(&ev);
}
static void read_pad(void) {
    static fd_pad_map map;
    pthread_mutex_lock(&lock);
    uint16_t held = pad_held, pressed = pad_pressed;
    pad_pressed = 0;
    int sw = swapped;
    key_speed = always_run ? 1000 : KEY_RSHIFT;   // (over NUMKEYS: the engine's own "always run")
    pthread_mutex_unlock(&lock);
    fd_pad_step(&map, held, pressed, fd_menu_state(), fd_menu_is_root(), sw, post_key, NULL);
}
void fd_bind_keys(void) {
    key_up = KEY_UPARROW; key_down = KEY_DOWNARROW; key_left = KEY_LEFTARROW; key_right = KEY_RIGHTARROW;
    key_strafeleft = KEY_STRAFE_L; key_straferight = KEY_STRAFE_R;
    key_fire = KEY_FIRE; key_use = KEY_USE; key_strafe = KEY_RALT; key_speed = KEY_RSHIFT;
    key_nextweapon = FD_KEY_NEXT; key_prevweapon = FD_KEY_PREV;
    key_map_toggle = KEY_TAB;
    key_menu_activate = KEY_ESCAPE; key_menu_up = KEY_UPARROW; key_menu_down = KEY_DOWNARROW;
    key_menu_left = KEY_LEFTARROW; key_menu_right = KEY_RIGHTARROW; key_menu_back = KEY_BACKSPACE;
    key_menu_forward = KEY_ENTER; key_menu_confirm = 'y'; key_menu_abort = 'n';
}
void I_InitInput(void) {}
void I_GetEvent(void) { read_pad(); }

// ---- i_video.c's part
struct color colors[256];
boolean palette_changed;
byte *I_VideoBuffer;
boolean screensaver_mode, screenvisible;
float mouse_acceleration = 2.0;
int mouse_threshold = 10, usegamma, usemouse, vanilla_keyboard_mapping = 1;

void I_InitGraphics(void) {
    I_VideoBuffer = Z_Malloc(SCREENWIDTH * SCREENHEIGHT, PU_STATIC, NULL);
    memset(I_VideoBuffer, 0, SCREENWIDTH * SCREENHEIGHT);
    screenvisible = true;
}
void I_ShutdownGraphics(void) {}
void I_StartFrame(void) {}
void I_StartTic(void) { read_pad(); }
void I_UpdateNoBlit(void) {}
void I_ReadScreen(byte *scr) { memcpy(scr, I_VideoBuffer, SCREENWIDTH * SCREENHEIGHT); }
void I_SetPalette(byte *palette) {
    for (int i = 0; i < 256; i++) {
        colors[i].r = gammatable[usegamma][*palette++];
        colors[i].g = gammatable[usegamma][*palette++];
        colors[i].b = gammatable[usegamma][*palette++];
    }
    palette_changed = true;
}
void I_FinishUpdate(void) {
    pthread_mutex_lock(&lock);
    memcpy(pic, I_VideoBuffer, sizeof pic);
    for (int i = 0; i < 256; i++) {
        pic_pal[i * 3] = (uint8_t)colors[i].r;
        pic_pal[i * 3 + 1] = (uint8_t)colors[i].g;
        pic_pal[i * 3 + 2] = (uint8_t)colors[i].b;
    }
    pic_seq++;
    pthread_mutex_unlock(&lock);
}
int I_GetPaletteIndex(int r, int g, int b) {
    int best = 0, best_diff = 1 << 30;
    for (int i = 0; i < 256; i++) {
        int dr = r - (int)colors[i].r, dg = g - (int)colors[i].g, db = b - (int)colors[i].b, d = dr * dr + dg * dg + db * db;
        if (d < best_diff) { best = i; best_diff = d; }
    }
    return best;
}
void I_BeginRead(void) {}
void I_EndRead(void) {}
void I_SetWindowTitle(char *title) { (void)title; }
void I_GraphicsCheckCommandLine(void) {}
void I_SetGrabMouseCallback(grabmouse_callback_t func) { (void)func; }
void I_EnableLoadingDisk(void) {}
void I_BindVideoVariables(void) { M_BindVariable("usegamma", &usegamma); }
void I_DisplayFPSDots(boolean on) { (void)on; }
void I_CheckIsScreensaver(void) {}
void DG_Init(void) {}
void DG_DrawFrame(void) {}
int DG_GetKey(int *pressed, unsigned char *key) { (void)pressed; (void)key; return 0; }
void DG_SetWindowTitle(const char *title) { (void)title; }

// ---- errors and leaving
void fd_fatal(const char *why) {
    if (testing && fd_test_fatal) fd_test_fatal(why);
    pthread_mutex_lock(&lock);
    snprintf(error_text, sizeof error_text, "%s", why);
    state = FD_DEAD;
    has_game = 0;
    pthread_cond_broadcast(&wake);
    pthread_mutex_unlock(&lock);
    pthread_exit(NULL);
}
void fd_leave(void) {
    pthread_mutex_lock(&lock);
    leave = 1;
    want_run = 0;
    pthread_mutex_unlock(&lock);
}
void fd_note(const char *text) {
    pthread_mutex_lock(&lock);
    snprintf(note_text, sizeof note_text, "%s", text);
    pthread_mutex_unlock(&lock);
}

// ---- the thread
static void between_tics(void) {
    static int saved_level;
    int level = fd_level();
    if (!level) saved_level = 0;
    else if (level != saved_level && fd_level_time() >= 10 && fd_can_save()) {   // the start of each level is kept too
        fd_autosave();
        saved_level = level;
    }
    pthread_mutex_lock(&lock);
    has_game = level != 0;
    if (want_run && !stopping) {
        state = FD_RUNNING;
        pthread_mutex_unlock(&lock);
        return;
    }
    pthread_mutex_unlock(&lock);
    fd_autosave();
    M_SaveDefaults();
    pthread_mutex_lock(&lock);
    state = FD_PAUSED;
    stopped_at = mono();
    pthread_cond_broadcast(&wake);
    while (!want_run && !stopping)
        pthread_cond_wait(&wake, &lock);
    stopped_for += mono() - stopped_at;
    int end = stopping, open = open_next;
    open_next = FD_OPEN_NOTHING;
    state = end ? FD_OFF : FD_RUNNING;
    pthread_cond_broadcast(&wake);
    pthread_mutex_unlock(&lock);
    if (end) pthread_exit(NULL);
    if (open) fd_open_menu(open);
}
static void set_args(const fd_start_args *a) {
    static char wad[512], slot[4];
    snprintf(wad, sizeof wad, "%s", a->wad);
    fd_save_dir = strdup(a->save_dir);
    fd_config_dir = strdup(a->config_dir);
    args[n_args++] = "fruitdoom";
    args[n_args++] = "-iwad";
    args[n_args++] = wad;
    if (a->load_slot >= 0) {
        snprintf(slot, sizeof slot, "%d", a->load_slot);
        args[n_args++] = "-loadgame";
        args[n_args++] = slot;
    }
}
static void *run(void *unused) {
    (void)unused;
    doomgeneric_Create(n_args, args);
    pthread_mutex_lock(&lock);
    int open = open_next;
    open_next = FD_OPEN_NOTHING;
    pthread_mutex_unlock(&lock);
    if (open) fd_open_menu(open);
    for (;;) {
        between_tics();
        doomgeneric_Tick();
    }
    return NULL;
}

int fd_start(const fd_start_args *a) {
    if (state != FD_OFF || n_args) return -1;
    set_args(a);
    open_next = a->open;
    want_run = 1;
    state = FD_LOADING;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 2 << 20);
    int bad = pthread_create(&thread, &at, run, NULL);
    pthread_attr_destroy(&at);
    if (bad) state = FD_OFF;
    return bad ? -1 : 0;
}
void fd_run(int on, int open) {
    pthread_mutex_lock(&lock);
    want_run = on;
    if (on) { if (open) open_next = open; leave = 0; } else { pad_held = pad_pressed = 0; }
    pthread_cond_broadcast(&wake);
    pthread_mutex_unlock(&lock);
}
void fd_stop(void) {
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += 3;
    pthread_mutex_lock(&lock);
    if (state != FD_OFF && state != FD_DEAD) {
        stopping = 1;
        pthread_cond_broadcast(&wake);
        while (state != FD_OFF && state != FD_DEAD)
            if (pthread_cond_timedwait(&wake, &lock, &until)) break;
    }
    pthread_mutex_unlock(&lock);
}
#define LOCKED(type, expr) do { pthread_mutex_lock(&lock); type v_ = (expr); pthread_mutex_unlock(&lock); return v_; } while (0)
int fd_state(void) { LOCKED(int, state); }
int fd_has_game(void) { LOCKED(int, has_game); }
int fd_take_leave(void) {
    pthread_mutex_lock(&lock);
    int v = leave && (state == FD_PAUSED || state == FD_DEAD);
    if (v) leave = 0;
    pthread_mutex_unlock(&lock);
    return v;
}
const char *fd_error(void) { return error_text; }   // (written once, before FD_DEAD)
int fd_take_note(char *out, int size) {
    pthread_mutex_lock(&lock);
    int v = !!note_text[0];
    if (v) snprintf(out, (size_t)size, "%s", note_text);
    note_text[0] = 0;
    pthread_mutex_unlock(&lock);
    return v;
}
void fd_pad(uint16_t held, uint16_t pressed) {
    pthread_mutex_lock(&lock);
    pad_held = held;
    pad_pressed |= pressed;
    pthread_mutex_unlock(&lock);
}
void fd_set_swapped(int on) { pthread_mutex_lock(&lock); swapped = on; pthread_mutex_unlock(&lock); }
void fd_set_always_run(int on) { pthread_mutex_lock(&lock); always_run = on; pthread_mutex_unlock(&lock); }
int fd_picture(uint8_t *out, uint8_t *pal, unsigned *seq) {
    pthread_mutex_lock(&lock);
    int got = pic_seq != *seq;
    if (got) {
        memcpy(out, pic, sizeof pic);
        memcpy(pal, pic_pal, sizeof pic_pal);
        *seq = pic_seq;
    }
    pthread_mutex_unlock(&lock);
    return got;
}

// ---- tests
extern boolean singletics;
void fd_test_begin(const fd_start_args *a, int argc, char **argv) {
    testing = 1;
    set_args(a);
    for (int i = 0; i < argc && n_args < 16; i++) args[n_args++] = argv[i];
    singletics = true;
    doomgeneric_Create(n_args, args);
}
void fd_test_tic(uint16_t held, uint16_t pressed) {
    fd_pad(held, pressed);
    test_ms += 29;
    doomgeneric_Tick();
}
