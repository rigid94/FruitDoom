// FruitDoom - Doom on the GTA VI phone (a FruitBasket app), with Freedoom's levels.
// The engine (port/engine.c) runs on its own thread; this file is the app around it, on FruitBasket's main thread:
// the start screen, settings, the picture, the pad and the sound. Every screen is drawn here, onto twelve textures
// that cover the phone (layout.py): the game's picture at the top, the buttons under it.
//   D-pad      move and turn                 Cross / Square   fire / open doors (Settings swaps them)
//   L1 / R1    step left / right             Triangle / R3    next / previous weapon
//   L3         map                           Circle, Options  Doom's menu (Quit there: back to the start screen)
// The phone put away: the engine stops between two tics and saves; back: Doom's menu is open, so nobody is shot
// while looking. GTA itself does not pause.
#include "app_gen.h"
#include "phone.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "port/bc7.h"
#include "port/draw.h"
#include "port/fd.h"
#include "port/wads.h"
#include "port/fd_app.h"
#include "port/look.h"

#define W FS_W
#define H FS_H
#define BG 0x140c0c
#define PANEL 0x2a1818
#define SEL 0x5c2020
#define RED 0xe8492c
#define INK 0xf2e6dc
#define DIM 0xa8968a
#define PIC_H 288   // 320 x 200 at Doom's own 4:3 shape: 384 x 288

static const struct { int x, y, side; } tiles[FS_TILES] = FS_TILE_LIST;
static int slot_of(int i) { return i ? PIC_HD0 + i - 1 : PIC_CANVAS; }

enum { S_UNPACK, S_START, S_PLAY, S_SETTINGS, S_GAMES, S_ABOUT, S_ERROR, S_RESTART };
static int state = S_UNPACK, sel, visible, dirty = 1;
static char message[400];

// settings (prefs)
static int swapped, always_run = 1, sound_out;   // sound_out: 0 TV and controller, 1 TV, 2 controller, 3 off
static const char *const SOUND_NAMES[] = {"TV and controller", "TV", "Controller", "Off"};
static const unsigned SOUND_FLAGS[] = {PHONE_AUDIO_TV | PHONE_AUDIO_PAD, PHONE_AUDIO_TV, PHONE_AUDIO_PAD, 0};

// games
static fd_wad wads[FD_MAX_WADS];
static int n_wads, cur_wad, started;
static char save_dir[600], wad_dir[520], config_dir[520];
static uint8_t title_rgb[320 * 200 * 3];
static int have_title;

// picture
static uint8_t pix[320 * 200], pal[768], game_rgb[320 * 200 * 3];
static unsigned pic_seq;
static int have_game_pic;
static uint8_t shot[W * H * 4];
static uint64_t sent[FS_TILES];
static uint8_t packed[FS_TILES][256 * 256];
static int packed_any;
static double painted_t;
static char note[128];
static double note_until;

// sound
// The sound service (FruitBasket's audiod) keeps a 512-frame cushion in front of a stream's first packet and throws the
// whole queue away if a packet would take it past 1536 frames. So: small packets, and our own count of what it holds.
#define PACKET 256
#define PRIME 512
#define FILL 896   // top up while it holds less than this: 896..1152 after a packet, at most 1408 with one block unplayed
static int audio = -1, audio_flags = -1, sound_on;
static double audio_retry, audio_t, audio_est;   // audio_est: frames we think the sound service still holds
static int16_t block[PACKET * 2];
// For the log: how the sound and the main loop are doing, over the last ten seconds of play
static struct { double since, gap_max, paint_sum, paint_max, last_tick; int ticks, paints, dry, packets; } st;
static double mono(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static double tick_now, tick_mono;   // app_tick's clock and when it started, for the time in the middle of a tick
static double now_in_tick(void) { return tick_now + (mono() - tick_mono); }

// Circle: the app's on every screen but the start screen (as sdk/react-native/circle.h: taken at once, used 0.15 s
// later, given back only once it is up, never kept while hidden)
static int circle_owned;
static double circle_since;
static int circle_deliver;

// ---- the bundled Freedoom (res.S)
extern const uint8_t fd_wad_packed[], fd_wad_packed_end[];
#include "freedoom_gen.h"   // FD_WAD_SIZE, FD_WAD_SHA256

static void say(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(message, sizeof message, fmt, ap);
    va_end(ap);
    dirty = 1;
}

static void choose_wad(int i) {
    cur_wad = i;
    have_title = n_wads ? fd_wad_title(wads[i].path, title_rgb) : 0;
    if (n_wads) look_load(wads[i].path);
    snprintf(save_dir, sizeof save_dir, "%s/saves/%s/", phone_dir(), n_wads ? wads[i].file : "none");
    dirty = 1;
}
static void find_wads(void) {
    char want[64];
    phone_pref_text("wad", want, sizeof want, "freedoom1.wad");
    n_wads = fd_wad_list(wad_dir, wads, FD_MAX_WADS);
    int pick = 0;
    for (int i = 0; i < n_wads; i++)
        if (!strcmp(wads[i].file, want)) pick = i;
    choose_wad(pick);
}

void app_init(void) {
    swapped = !!phone_pref_int("swapped", 0);
    always_run = !!phone_pref_int("always_run", 1);
    sound_out = phone_pref_int("sound", 0);
    if (sound_out < 0 || sound_out > 3) sound_out = 0;
    fd_set_swapped(swapped);
    fd_set_always_run(always_run);
    snprintf(wad_dir, sizeof wad_dir, "%s/wads", phone_dir());
    snprintf(config_dir, sizeof config_dir, "%s/", phone_dir());
    say("Getting Freedoom ready...");
}
void app_stop(void) {
    fd_stop();
    if (audio > 0) phone_audio_close(audio);
    audio = -1;
    audio_est = 0;
}
void app_event(int ev) { (void)ev; }

static int autosave_name(char *out, int size) {
    char path[700];
    snprintf(path, sizeof path, "%sdoomsav%d.dsg", save_dir, FD_AUTOSAVE_SLOT);
    return fd_save_name(path, out, size);
}

// ---- the start screen's rows
enum { R_RESUME, R_NEW, R_LOAD, R_SETTINGS, R_GAMES, R_ABOUT };
static int rows[8], n_rows;
static void make_rows(void) {
    char name[32];
    n_rows = 0;
    if (n_wads && ((started && fd_has_game()) || autosave_name(name, sizeof name))) rows[n_rows++] = R_RESUME;
    if (n_wads) { rows[n_rows++] = R_NEW; rows[n_rows++] = R_LOAD; }
    rows[n_rows++] = R_SETTINGS;
    if (n_wads > 1 || (n_wads == 1 && strcmp(wads[0].file, "freedoom1.wad"))) rows[n_rows++] = R_GAMES;
    rows[n_rows++] = R_ABOUT;
    if (sel >= n_rows) sel = n_rows - 1;
    if (sel < 0) sel = 0;
}
static void row_text(int r, char *top, char *sub, size_t n) {
    char name[32];
    sub[0] = 0;
    switch (r) {
    case R_RESUME:
        snprintf(top, n, "Resume");
        if (started && fd_has_game()) snprintf(sub, n, "Where you left off");
        else if (autosave_name(name, sizeof name)) snprintf(sub, n, "%s", name);
        break;
    case R_NEW: snprintf(top, n, "New game"); snprintf(sub, n, "%s", wads[cur_wad].title); break;
    case R_LOAD: snprintf(top, n, "Load game"); snprintf(sub, n, "Your saves in %s", wads[cur_wad].title); break;
    case R_SETTINGS: snprintf(top, n, "Settings"); snprintf(sub, n, "Fire button, always run, sound"); break;
    case R_GAMES: snprintf(top, n, "Choose game"); snprintf(sub, n, "%d games in the wads folder", n_wads); break;
    case R_ABOUT: snprintf(top, n, "About"); snprintf(sub, n, "Credits, licences, adding your own WAD"); break;
    }
}

// ---- the engine
static void restart_app(const char *why) {
    // FruitBasket restarts an app whose owner file changed: the engine can't start twice in one process
    char path[600], token[40];
    snprintf(path, sizeof path, "%s/owner", phone_dir());
    snprintf(token, sizeof token, "fruitdoom-%lx-%x", (unsigned long)(phone_now() * 1000), (unsigned)rand());
    FILE *f = fopen(path, "w");
    if (f) { fputs(token, f); fclose(f); }
    say("%s FruitDoom starts again in about 10 seconds.", why);
    state = S_RESTART;
}
static void play(int open) {
    char name[32];
    if (!started) {
        fd_mkdirs(save_dir);
        fd_start_args a = {wads[cur_wad].path, save_dir, config_dir, -1, open};
        if (open == FD_OPEN_NOTHING) {
            if (autosave_name(name, sizeof name)) a.load_slot = FD_AUTOSAVE_SLOT;
            else a.open = FD_OPEN_NEW;
        }
        if (fd_start(&a)) { say("The game could not be started."); state = S_ERROR; return; }
        started = 1;
        phone_log("starting %s (%s)%s", wads[cur_wad].title, wads[cur_wad].path, a.load_slot >= 0 ? ", from the autosave" : "");
    } else fd_run(1, open);
    have_game_pic = 0;
    state = S_PLAY;
    dirty = 1;
}

// ---- sound, topped up at every tick and between the pictures' tiles (which take the longest on the main thread)
static void sound_tick(double now) {
    if (!sound_on || !SOUND_FLAGS[sound_out]) { audio_est = 0; audio_t = now; return; }
    if (audio > 0 && audio_flags != (int)SOUND_FLAGS[sound_out]) { phone_audio_close(audio); audio = -1; }
    if (audio <= 0) {
        if (now < audio_retry) return;
        audio = phone_audio_open(SOUND_FLAGS[sound_out] | PHONE_AUDIO_APP_SHOWN);
        if (audio <= 0) { audio_retry = now + 1; return; }
        audio_flags = (int)SOUND_FLAGS[sound_out];
        audio_est = 0; audio_t = now;
    }
    double dt = now - audio_t;
    if (dt < 0 || dt > 1) dt = 0;   // (a clock jump)
    audio_t = now;
    audio_est -= dt * 48000;
    if (audio_est <= 0) {           // it ran dry: it starts again behind a fresh cushion
        if (audio_est < -PACKET / 2 && st.packets) st.dry++;
        audio_est = 0;
    }
    while (audio_est < FILL) {
        fd_mix(block, PACKET);
        if (phone_audio_write(audio, block, PACKET) != PACKET) { audio_est = 0; break; }
        audio_est += (audio_est <= 0 ? PRIME : 0) + PACKET;
        st.packets++;
    }
}

// ---- the pad
static int step(uint16_t pressed, int *v, int n) {   // Up / Down through n rows
    if (pressed & PHONE_PAD_UP) { *v = (*v + n - 1) % n; return 1; }
    if (pressed & PHONE_PAD_DOWN) { *v = (*v + 1) % n; return 1; }
    return 0;
}
static void settings_change(int row, int dir) {
    if (row == 0) { swapped = !swapped; phone_pref_set_int("swapped", swapped); fd_set_swapped(swapped); }
    else if (row == 1) { always_run = !always_run; phone_pref_set_int("always_run", always_run); fd_set_always_run(always_run); }
    else if (row == 2) { sound_out = (sound_out + (dir < 0 ? 3 : 1)) % 4; phone_pref_set_int("sound", sound_out); }
    phone_pref_save();
    dirty = 1;
}
void fd_app_pad(uint16_t held, uint16_t pressed, double now) {
    (void)now;
    uint16_t circle = circle_deliver ? (pressed & PHONE_PAD_CIRCLE) : 0;
    if (!circle_deliver) { held &= (uint16_t)~PHONE_PAD_CIRCLE; pressed &= (uint16_t)~PHONE_PAD_CIRCLE; }
    switch (state) {
    case S_PLAY:
        fd_pad(held, pressed);
        return;
    case S_START:
        if (step(pressed, &sel, n_rows)) dirty = 1;
        if (pressed & PHONE_PAD_CROSS) {
            switch (rows[sel]) {
            case R_RESUME: play(FD_OPEN_NOTHING); break;
            case R_NEW: play(FD_OPEN_NEW); break;
            case R_LOAD: play(FD_OPEN_LOAD); break;
            case R_SETTINGS: state = S_SETTINGS; sel = 0; break;
            case R_GAMES: state = S_GAMES; sel = cur_wad; break;
            case R_ABOUT: state = S_ABOUT; break;
            }
            dirty = 1;
        }
        return;
    case S_SETTINGS:
        if (step(pressed, &sel, 3)) dirty = 1;
        if (pressed & (PHONE_PAD_CROSS | PHONE_PAD_RIGHT)) settings_change(sel, 1);
        if (pressed & PHONE_PAD_LEFT) settings_change(sel, -1);
        break;
    case S_GAMES:
        if (step(pressed, &sel, n_wads)) dirty = 1;
        if ((pressed & PHONE_PAD_CROSS) && sel != cur_wad) {
            phone_pref_set_text("wad", wads[sel].file);
            phone_pref_save();
            if (started) { restart_app("Changing the game."); return; }
            choose_wad(sel);
            state = S_START;
            sel = 0;
        } else if (pressed & PHONE_PAD_CROSS) { state = S_START; sel = 0; }
        break;
    case S_ERROR:
        if (pressed & PHONE_PAD_CROSS) { if (started) restart_app("Starting over."); else { state = S_START; dirty = 1; } return; }
        break;
    }
    if (circle && state != S_START && state != S_RESTART) { state = S_START; sel = 0; dirty = 1; }
}

// ---- drawing: everything on the game's own stone, in its red menu letters (port/look.c)
// A 320 x 200 picture to 384 x 288 at the top, at Doom's own 4:3 shape. "Sharp bilinear": each game pixel stays a
// solid block and only the seams between blocks are blended, so it is neither blurry nor uneven.
static void blit_320(const uint8_t *rgb) {
    static int xs[W], xf[W], ys[PIC_H], yf[PIC_H], made;
    if (!made) {
        for (int x = 0; x < W; x++) {
            int v = (x * 2 + 1) * 320 * 128 / W - 128;
            if (v < 0) v = 0;
            xs[x] = v >> 8; xf[x] = (v & 255) - 128; xf[x] = xf[x] * W / 320 + 128;
            xf[x] = xf[x] < 0 ? 0 : xf[x] > 256 ? 256 : xf[x];
            if (xs[x] >= 319) { xs[x] = 318; xf[x] = 256; }
        }
        for (int y = 0; y < PIC_H; y++) {
            int v = (y * 2 + 1) * 200 * 128 / PIC_H - 128;
            if (v < 0) v = 0;
            ys[y] = v >> 8; yf[y] = (v & 255) - 128; yf[y] = yf[y] * PIC_H / 200 + 128;
            yf[y] = yf[y] < 0 ? 0 : yf[y] > 256 ? 256 : yf[y];
            if (ys[y] >= 199) { ys[y] = 198; yf[y] = 256; }
        }
        made = 1;
    }
    for (int y = 0; y < PIC_H; y++) {
        const uint8_t *r0 = rgb + ys[y] * 960, *r1 = r0 + 960;
        int fy = yf[y];
        uint8_t *d = shot + (size_t)y * W * 4;
        for (int x = 0; x < W; x++, d += 4) {
            const uint8_t *a = r0 + xs[x] * 3, *b = r1 + xs[x] * 3;
            int fx = xf[x];
            for (int k = 0; k < 3; k++) {
                int top = a[k] * (256 - fx) + a[k + 3] * fx, bot = b[k] * (256 - fx) + b[k + 3] * fx;
                d[k] = (uint8_t)((top * (256 - fy) + bot * fy) >> 16);
            }
        }
    }
}
static void draw_frame(const fs_canvas *c, int top) {
    look_back(c, 0, 0, W, H);
    if (top) {
        if (have_title) blit_320(title_rgb);   // the game's own title picture where its picture goes
        else look_text(c, (W - look_text_w("FRUITDOOM", 4)) / 2, 120, "FRUITDOOM", 4);
        look_rule(c, PIC_H);
    }
}
static void heading(const fs_canvas *c, const char *text) {
    look_text(c, (W - look_text_w(text, 3)) / 2, 26, text, 3);
    look_rule(c, 70);
}
static void footer(const fs_canvas *c, const char *a, const char *b) {
    if (a) cv_wrap(c, 12, H - 58, W - 24, a, 0, DIM, 1);
    if (b) cv_wrap(c, 12, H - 36, W - 24, b, 0, DIM, 1);
}
static void draw_row(const fs_canvas *c, int y, int h, int on, const char *top, const char *sub) {
    look_panel(c, 10, y, W - 20, h, on);
    if (on) look_skull(c, 16, y + (h - 19) / 2, 0);
    int ty = sub && sub[0] ? y + 7 : y + (h - look_text_h(2)) / 2;
    look_text(c, 46, ty, top, 2);
    if (sub && sub[0]) cv_text(c, 46, y + 27, sub, 0, on ? INK : DIM);
}
static void draw_start(const fs_canvas *c) {
    draw_frame(c, 1);
    int y = PIC_H + 16;
    if (!n_wads) {
        cv_wrap(c, 20, y, W - 40, message[0] ? message : "No game found. Copy a WAD to the wads folder (see About).", 0, INK, 1);
    } else if (message[0]) {
        y = cv_wrap(c, 20, y, W - 40, message, 0, INK, 1) + 6;
    }
    for (int i = 0; i < n_rows; i++, y += 52) {
        char top[64], sub[96];
        row_text(rows[i], top, sub, sizeof top);
        draw_row(c, y, 48, i == sel, top, sub);
    }
    footer(c, "Cross: choose", "Circle: leave FruitDoom");
}
static void draw_settings(const fs_canvas *c) {
    char sub[96];
    draw_frame(c, 0);
    heading(c, "SETTINGS");
    int y = 92;
    draw_row(c, y, 48, sel == 0, swapped ? "FIRE: SQUARE" : "FIRE: CROSS", swapped ? "Cross opens doors and uses switches" : "Square opens doors and uses switches");
    y += 54;
    draw_row(c, y, 48, sel == 1, always_run ? "ALWAYS RUN: ON" : "ALWAYS RUN: OFF", "Doom's own speed toggle");
    y += 54;
    snprintf(sub, sizeof sub, "Plays on: %s", SOUND_NAMES[sound_out]);
    draw_row(c, y, 48, sel == 2, "SOUND", sub);
    y += 66;
    look_panel(c, 10, y, W - 20, 86, 0);
    cv_wrap(c, 22, y + 10, W - 44, "Sound and music volume are in Doom's own menu: Options, Sound volume. GTA's sound and radio keep playing; "
                                   "turn them down in GTA's settings if you like.", 0, DIM, 0);
    footer(c, "Cross or Left / Right: change", "Circle: back");
}
static void draw_games(const fs_canvas *c) {
    draw_frame(c, 0);
    heading(c, "CHOOSE GAME");
    int y = 92;
    for (int i = 0; i < n_wads && y < H - 110; i++, y += 54)
        draw_row(c, y, 48, i == sel, wads[i].title, i == cur_wad ? "Playing now" : wads[i].file);
    footer(c, started ? "Cross: choose (FruitDoom starts again)" : "Cross: choose", "Circle: back");
}
static void draw_about(const fs_canvas *c) {
    draw_frame(c, 0);
    heading(c, "FRUITDOOM");
    look_panel(c, 8, 84, W - 16, H - 140, 0);
    int y = cv_wrap(c, 18, 94, W - 36, "Version 0.1 by rigid94. Free software: GPL-3.0-or-later.", 0, INK, 1) + 10;
    y = cv_wrap(c, 18, y, W - 36,
                "The engine is doomgeneric and Chocolate Doom (GPL-2.0-or-later; id Software, Simon Howard and others), with Nuked "
                "OPL3 for the music (LGPL-2.1-or-later, Nuke.YKT). Letters: Aileron (SIL OFL).", 0, DIM, 0) + 10;
    y = cv_wrap(c, 18, y, W - 36,
                "Freedoom: Phase 1 0.13.0, Copyright (c) 2001-2024 Contributors to the Freedoom project. BSD 3-clause licence: "
                "see freedoom-COPYING.txt and freedoom-CREDITS.txt in the app's folder. The Freedoom project does not endorse this app.", 0, DIM, 0) + 10;
    y = cv_wrap(c, 18, y, W - 36,
                "Unofficial. Not made by or connected to id Software, ZeniMax, Bethesda or Rockstar Games.", 0, DIM, 0) + 10;
    y = cv_wrap(c, 18, y, W - 36,
                "Own a Doom WAD? Copy it over FTP to /data/fruitbasket/apps/fruitdoom/wads/ and pick it under Choose game. "
                "Saves are kept per game.", 0, INK, 0) + 10;
    cv_wrap(c, 18, y, W - 36, "GTA keeps running while you play: find a safe spot first.", 0, INK, 0);
    footer(c, NULL, "Circle: back");
}
static void draw_message(const fs_canvas *c, const char *foot1, const char *foot2) {
    draw_frame(c, 1);
    look_panel(c, 10, PIC_H + 20, W - 20, 120, 0);
    cv_wrap(c, 22, PIC_H + 32, W - 44, message, 0, INK, 1);
    footer(c, foot1, foot2);
}

// Playing: the picture on top, then one row per control, each a recessed panel with the button and what it does
static void draw_controls(const fs_canvas *c);
static void draw_game(const fs_canvas *c, double now) {
    static uint8_t base[W * H * 4];   // everything but the picture, drawn once (it costs more than the picture)
    static int base_key = -1;
    int key = swapped | look_ready() << 1;
    if (key != base_key) { draw_controls(c); memcpy(base, shot, sizeof base); base_key = key; }
    else memcpy(shot, base, sizeof base);
    if (have_game_pic) blit_320(game_rgb);
    else { cv_fill(c, 0, 0, W, PIC_H, 0, 255); look_text(c, (W - look_text_w("LOADING...", 3)) / 2, 128, "LOADING...", 3); }
    if (now < note_until) {   // a note over the top of the picture
        look_panel(c, 8, 8, W - 16, 48, 1);
        cv_wrap(c, 18, 14, W - 36, note, 0, INK, 1);
    }
}
static void draw_controls(const fs_canvas *c) {
    look_back(c, 0, 0, W, H);
    look_rule(c, PIC_H);
    static const struct { int b1, b2; const char *what; } help[] = {
        {LOOK_DPAD, -1, "MOVE AND TURN"}, {LOOK_CROSS, -1, "FIRE"}, {LOOK_SQUARE, -1, "OPEN / USE"},
        {LOOK_L1R1, -1, "STEP ASIDE"}, {LOOK_TRIANGLE, LOOK_R3, "NEXT / LAST GUN"}, {LOOK_L3, -1, "MAP"},
        {LOOK_CIRCLE, -1, "MENU / QUIT"}};
    int y = PIC_H + 12;
    for (int i = 0; i < 7; i++, y += 45) {
        const char *what = help[i].what;
        if (i == 1 && swapped) what = "OPEN / USE";
        if (i == 2 && swapped) what = "FIRE";
        look_panel(c, 8, y, W - 16, 40, 0);
        int x = 16 + look_button(c, 16, y + 3, help[i].b1);
        if (help[i].b2 >= 0) look_button(c, x + 6, y + 3, help[i].b2);
        look_text(c, 108, y + (40 - look_text_h(2)) / 2 + 1, what, 2);
    }
    cv_wrap(c, 12, H - 22, W - 24, "GTA keeps running while you play", 0, DIM, 1);
}

static uint64_t hash_tile(int i) {
    uint64_t h = 1469598103934665603ull;
    for (int y = 0; y < tiles[i].side; y++) {
        const uint32_t *row = (const uint32_t *)(const void *)(shot + ((size_t)(tiles[i].y + y) * W + (size_t)tiles[i].x) * 4);
        for (int x = 0; x < tiles[i].side; x++)
            h = (h ^ (row[x] & 0xffffff)) * 1099511628211ull;
    }
    return h ? h : 1;
}
static void paint(double now) {
    double t0 = mono();
    fs_canvas c = {shot, 0};
    switch (state) {
    case S_PLAY: draw_game(&c, now); break;
    case S_SETTINGS: draw_settings(&c); break;
    case S_GAMES: draw_games(&c); break;
    case S_ABOUT: draw_about(&c); break;
    case S_ERROR: draw_message(&c, "Cross: start again", "Circle: back"); break;
    case S_RESTART: draw_message(&c, NULL, NULL); break;
    case S_UNPACK: draw_message(&c, NULL, NULL); break;
    default: make_rows(); draw_start(&c); break;
    }
    for (int i = 0; i < FS_TILES; i++) {
        uint64_t h = hash_tile(i);
        if (h == sent[i]) continue;
        fs_bc7_pack(shot + ((size_t)tiles[i].y * W + (size_t)tiles[i].x) * 4, W * 4, tiles[i].side, packed[i]);
        if (!phone_picture(slot_of(i), packed[i], (uint32_t)(tiles[i].side * tiles[i].side))) sent[i] = h;
        packed_any = 1;
        sound_tick(now_in_tick());
    }
    double took = mono() - t0;
    st.paints++; st.paint_sum += took;
    if (took > st.paint_max) st.paint_max = took;
}

static void circle_tick(double now, uint16_t held) {
    int want = visible && state != S_START && state != S_UNPACK && state != S_RESTART, was = circle_owned;
    if (want && !circle_owned) { circle_owned = 1; circle_since = now; }
    else if (circle_owned && (!visible || (!want && !(held & PHONE_PAD_CIRCLE)))) circle_owned = 0;
    circle_deliver = circle_owned && now - circle_since >= 0.15;
    if (circle_owned != was) phone_int(INT_CIRCLE_APP, circle_owned);
}

static void unpack(void) {
    char why[200], path[700];
    for (size_t i = 0; i < sizeof FD_WAD_FILES / sizeof *FD_WAD_FILES; i++) {   // Freedoom's licence and credits next to it
        snprintf(path, sizeof path, "%s/freedoom-%s", phone_dir(), FD_WAD_FILES[i].name);
        struct stat st;
        if (stat(path, &st)) {
            FILE *f = fopen(path, "w");
            if (f) { fputs(FD_WAD_FILES[i].text, f); fclose(f); }
        }
    }
    if (fd_wad_unpack(wad_dir, fd_wad_packed, (int)(fd_wad_packed_end - fd_wad_packed), FD_WAD_SIZE, FD_WAD_SHA256, why, sizeof why)) {
        phone_log("%s", why);
        say("%s", why);
    } else message[0] = 0;
    find_wads();
    state = S_START;
    dirty = 1;
}

void app_tick(double now) {
    tick_now = now; tick_mono = mono();
    if (st.last_tick > 0 && tick_mono - st.last_tick > st.gap_max) st.gap_max = tick_mono - st.last_tick;
    st.last_tick = tick_mono;
    st.ticks++;
    if (tick_mono - st.since >= 10) {
        if (sound_on && st.paints)
            phone_log("last %.0f s: %d ticks, longest gap %.1f ms; %d pictures, %.1f ms each, longest %.1f ms; sound ran dry %d times, %d packets",
                      tick_mono - st.since, st.ticks, st.gap_max * 1e3, st.paints, st.paint_sum / st.paints * 1e3, st.paint_max * 1e3, st.dry, st.packets);
        memset(&st, 0, sizeof st);
        st.since = st.last_tick = tick_mono;
    }
    if (state == S_UNPACK && painted_t > 0) unpack();   // (after the screen saying so is up)
    int engine = started ? fd_state() : FD_OFF;
    if (!phone_live_picture_visible()) {
        if (visible) {
            visible = 0;
            circle_tick(now, 0);
            if (state == S_PLAY) fd_run(0, 0);   // stop between two tics and save
            for (int i = 0; i < FS_TILES; i++) phone_picture(slot_of(i), NULL, (uint32_t)(tiles[i].side * tiles[i].side));
        }
        return;
    }
    if (!visible) {
        visible = 1;
        dirty = 1;
        memset(sent, 0, sizeof sent);
        if (state == S_PLAY) fd_run(1, fd_has_game() ? FD_OPEN_MENU : FD_OPEN_NOTHING);
    }
    if (state == S_PLAY) {
        if (engine == FD_DEAD) {
            say("The game stopped: %s", fd_error());
            phone_log("engine error: %s", fd_error());
            state = S_ERROR;
        } else if (fd_take_leave()) {
            state = S_START;
            sel = 0;
            dirty = 1;
        } else {
            if (fd_picture(pix, pal, &pic_seq)) {
                for (int i = 0; i < 64000; i++) memcpy(game_rgb + i * 3, pal + pix[i] * 3, 3);
                have_game_pic = 1;
                dirty = 1;
            }
            if (fd_take_note(note, sizeof note)) { note_until = now + 6; dirty = 1; }
        }
    }
    uint16_t held = 0, pressed = 0;
    int fresh = phone_pad_state(&held, &pressed);
    circle_tick(now, held);
    if (fresh) fd_app_pad(held, pressed, now);
    sound_on = state == S_PLAY && engine == FD_RUNNING;
    sound_tick(now);
    if (dirty && (now - painted_t >= 1 / 31.0 || now < painted_t)) {
        painted_t = now;
        dirty = 0;
        paint(now);
    }
}

// ---- for the PC tests
int fd_app_frame(uint8_t *out) {
    size_t at = 0;
    for (int i = 0; i < FS_TILES; i++) {
        memcpy(out + at, packed[i], (size_t)(tiles[i].side * tiles[i].side));
        at += (size_t)(tiles[i].side * tiles[i].side);
    }
    return packed_any;
}
void fd_app_look(struct fd_app_look *o) {
    memset(o, 0, sizeof *o);
    o->state = state;
    o->paints = st.paints;
    o->paint_ms_avg = st.paints ? st.paint_sum / st.paints * 1e3 : 0;
    o->paint_ms_max = st.paint_max * 1e3;
    o->sel = sel;
    o->rows = n_rows;
    o->wads = n_wads;
    o->started = started;
    o->circle = circle_owned;
    o->sound_out = sound_out;
    o->swapped = swapped;
    snprintf(o->message, sizeof o->message, "%s", message);
}
