// fd.h - between the Doom engine and the phone app. FruitDoom, GPL-3.0-or-later.
// The engine runs on a thread of its own (engine.c). The app's main thread starts it, lets it run or stops it between
// two tics, hands it the pad and takes its finished pictures and sound.
#pragma once
#include <stdint.h>

// ---- for the app (main thread)
enum { FD_OFF, FD_LOADING, FD_RUNNING, FD_PAUSED, FD_DEAD };              // fd_state()
enum { FD_OPEN_NOTHING, FD_OPEN_MENU, FD_OPEN_NEW, FD_OPEN_LOAD };        // what is open when it runs (again)
#define FD_AUTOSAVE_SLOT 9
typedef struct {
    const char *wad, *save_dir, *config_dir;   // save_dir ends in "/"
    int load_slot;                             // 0..9, -1: none
    int open;                                  // FD_OPEN_*
} fd_start_args;
int fd_start(const fd_start_args *a);          // once per process: 0, or -1
void fd_run(int on, int open);                 // off: stop after the current tic and write the autosave
int fd_state(void);
int fd_has_game(void);                         // 1: a level is in progress, so "Resume" can go on with it
int fd_take_leave(void);                       // 1 once: the player chose Quit in Doom's menu
const char *fd_error(void);                    // FD_DEAD: why
int fd_take_note(char *out, int size);         // 1 once per note (a damaged save...)
void fd_stop(void);                            // when the app ends: autosave, end the thread (waits up to 3 s)
void fd_pad(uint16_t held, uint16_t pressed);
// A finished picture newer than *seq: 320 x 200 palette indexes and the palette (R, G, B). 1: got one
int fd_picture(uint8_t *pix, uint8_t *pal, unsigned *seq);
void fd_set_swapped(int on);                   // Square fires, Cross opens doors
void fd_set_always_run(int on);
// Sound: n frames of 48 kHz stereo (effects and music)
void fd_mix(int16_t *out, int n);

// ---- pad.c: buttons to Doom's keys (no state of its own, so it can be tested alone)
enum { FD_PLAY, FD_MENU, FD_MESSAGE, FD_ASKING };                         // what the engine is showing
typedef struct {
    uint16_t down;                             // buttons whose key is down
    uint8_t key[16];                           // the key each one pressed
    uint8_t repeat[16];
} fd_pad_map;
typedef void (*fd_key_fn)(void *arg, int down, int key);
void fd_pad_step(fd_pad_map *m, uint16_t held, uint16_t pressed, int showing, int root, int swapped, fd_key_fn key, void *arg);
#define FD_KEY_NEXT 0x91
#define FD_KEY_PREV 0x92

// ---- called by the engine (engine thread)
extern char *fd_config_dir, *fd_save_dir;
void fd_fatal(const char *why) __attribute__((noreturn));
void fd_leave(void);
void fd_note(const char *text);
void fd_bind_keys(void);
int fd_save_ok(const char *path, int version);             // saves.c: a whole save of this engine version
int fd_save_name(const char *path, char *out, int size);   // its name; 0: no such (whole) save

// ---- in the engine, for the port (engine thread, between two tics)
int fd_menu_state(void);
int fd_menu_is_root(void);
void fd_open_menu(int which);
int fd_autosave(void);
int fd_can_save(void);
int fd_level(void);                            // episode * 100 + map, 0: not in a game
int fd_level_time(void);                       // tics

// ---- locks (mixer.c): the sound state is shared by the engine thread and fd_mix's
void fd_sound_lock(void);
void fd_sound_unlock(void);
void fd_opl_render(int16_t *out, int n);       // music/opl_phone.c

// ---- tests: the engine on the caller's thread with a clock of its own
void fd_test_begin(const fd_start_args *a, int argc, char **argv);
void fd_test_tic(uint16_t held, uint16_t pressed);
extern void (*fd_test_fatal)(const char *why);
