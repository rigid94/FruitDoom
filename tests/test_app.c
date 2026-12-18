// The app on the desktop phone with the real engine (its own thread, real time): Freedoom is unpacked, the start
// screen, Settings and About, a new game (episode and skill from Doom's menus), playing with held buttons, the phone
// put away (the engine stops and saves) and back (Doom's menu is open), Quit back to the start screen, Resume from the
// autosave. What the phone would show at each step is saved (test-N.bin: 384 x 640 of BC7 in slot order; frames.py).
#include "phone_desktop.h"
#include "app_gen.h"
#include "../port/bc7.h"
#include "../port/fd.h"
#include "../port/fd_app.h"
#include "../port/screen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { S_UNPACK, S_START, S_PLAY, S_SETTINGS, S_GAMES, S_ABOUT, S_ERROR, S_RESTART };   // (as app.c)
static int checks;
static struct fd_app_look L;
static void look(void) { fd_app_look(&L); }
#define CHECK(c) do { checks++; if (!(c)) { look(); printf("FAILED line %d: %s (state %d, sel %d, rows %d, wads %d, message: %s)\n", __LINE__, #c, L.state, L.sel, L.rows, L.wads, L.message); exit(1); } } while (0)

static double clock_s = 1;
static void run(int ms, uint16_t held, uint16_t pressed) {   // real time passes too: the engine is a real thread
    for (int t = 0; t < ms; t += 10) {
        usleep(10 * 1000);
        clock_s += .01;
        desktop_advance(10);
        fd_app_pad(held, pressed, clock_s);   // the console gives a sample every tick, pressed or not
        pressed = 0;
    }
    look();
}
static void tap(uint16_t b) { run(80, b, b); run(250, 0, 0); }
#define WAIT(cond, ms) do { int t_; for (t_ = 0; t_ < (ms) && !(cond); t_ += 50) run(50, 0, 0); CHECK(cond); } while (0)

static const struct { int x, y, side; } tiles[FS_TILES] = FS_TILE_LIST;
static uint8_t frame[FS_W * FS_H], rgb[FS_W * FS_H * 3];
static void decode(void) {
    static uint8_t tile[256 * 256 * 3];
    size_t at = 0;
    CHECK(fd_app_frame(frame));
    for (int i = 0; i < FS_TILES; i++) {
        fs_bc7_unpack(frame + at, tiles[i].side, tile);
        for (int y = 0; y < tiles[i].side; y++)
            memcpy(rgb + ((size_t)(tiles[i].y + y) * FS_W + (size_t)tiles[i].x) * 3, tile + (size_t)y * (size_t)tiles[i].side * 3, (size_t)tiles[i].side * 3);
        at += (size_t)(tiles[i].side * tiles[i].side);
    }
}
static void save(int n) {
    char name[64];
    run(100, 0, 0);   // (painted at most 31 times a second)
    decode();
    snprintf(name, sizeof name, "test-%d.bin", n);
    FILE *f = fopen(name, "wb");
    CHECK(f && fwrite(frame, 1, sizeof frame, f) == sizeof frame);
    fclose(f);
    printf("  screen %d saved\n", n);
}
static uint64_t picture_hash(void) {   // the game's part of the screen
    decode();
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < FS_W * 288 * 3; i += 3) h = (h ^ rgb[i] ^ (uint64_t)rgb[i + 1] << 8) * 1099511628211ull;
    return h;
}
static int bright(void) {   // how much of the game's part is not dark
    int n = 0;
    for (int i = 0; i < FS_W * 288 * 3; i += 3) n += rgb[i] + rgb[i + 1] + rgb[i + 2] > 120;
    return n;
}

#define CROSS PHONE_PAD_CROSS
#define CIRCLE PHONE_PAD_CIRCLE
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    desktop_caps(0xffffffffu);
    desktop_start();
    desktop_phone(1, 1, 1);
    desktop_event(PHONE_EV_PAGE(0));

    printf("first start: Freedoom unpacked, start screen\n");
    WAIT(L.state == S_START, 20000);
    run(200, 0, 0);
    struct stat st;
    CHECK(!stat("wads/freedoom1.wad", &st) && st.st_size == 28795076);
    CHECK(!stat("freedoom-COPYING.txt", &st) && st.st_size > 1000);
    CHECK(L.wads == 1 && L.rows == 4 && !L.message[0]);   // New game, Load, Settings, About (no save yet: no Resume)
    CHECK(!L.circle);                                      // Circle leaves the app from here
    save(1);
    decode();
    CHECK(bright() > 20000);                               // Freedoom's title picture at the top

    printf("settings\n");
    tap(PHONE_PAD_DOWN); tap(PHONE_PAD_DOWN);
    CHECK(L.sel == 2);
    tap(CROSS);
    CHECK(L.state == S_SETTINGS);
    run(300, 0, 0);
    CHECK(L.circle);
    tap(CROSS);
    CHECK(L.swapped == 1);
    tap(PHONE_PAD_DOWN); tap(PHONE_PAD_DOWN); tap(PHONE_PAD_RIGHT);
    CHECK(L.sound_out == 1);
    save(2);
    tap(PHONE_PAD_LEFT); tap(PHONE_PAD_UP); tap(PHONE_PAD_UP); tap(CROSS);
    CHECK(L.sound_out == 0 && L.swapped == 0);
    tap(CIRCLE);
    CHECK(L.state == S_START);
    run(300, 0, 0);
    CHECK(!L.circle);

    printf("about\n");
    tap(PHONE_PAD_DOWN); tap(PHONE_PAD_DOWN); tap(PHONE_PAD_DOWN);
    CHECK(L.sel == 3);
    tap(CROSS);
    CHECK(L.state == S_ABOUT);
    save(3);
    run(200, 0, 0);
    tap(CIRCLE);
    CHECK(L.state == S_START);

    printf("new game: Doom's episode and skill menus\n");
    CHECK(L.sel == 0);
    tap(CROSS);
    CHECK(L.state == S_PLAY && L.started);
    WAIT(fd_state() == FD_RUNNING, 15000);
    run(1500, 0, 0);
    save(4);   // the episode menu over the demo
    CHECK(fd_menu_state() == FD_MENU);
    tap(CROSS);   // Outpost Outbreak
    run(300, 0, 0);
    tap(CROSS);   // the default skill
    WAIT(fd_has_game(), 5000);
    run(2000, 0, 0);
    CHECK(fd_menu_state() == FD_PLAY);
    save(5);

    printf("playing: walk, turn, fire\n");
    uint64_t before = picture_hash();
    run(1200, PHONE_PAD_UP | CROSS, PHONE_PAD_UP | CROSS);
    run(800, PHONE_PAD_LEFT | PHONE_PAD_L1, PHONE_PAD_LEFT | PHONE_PAD_L1);
    run(300, 0, 0);
    CHECK(picture_hash() != before);
    save(6);

    printf("phone put away: the engine stops and saves\n");
    desktop_phone(1, 1, 0);
    run(100, 0, 0);
    WAIT(fd_state() == FD_PAUSED, 3000);
    CHECK(!L.circle);
    CHECK(fd_save_ok("saves/freedoom1.wad/doomsav9.dsg", 0));
    char name[32];
    CHECK(fd_save_name("saves/freedoom1.wad/doomsav9.dsg", name, sizeof name) && !strncmp(name, "E1M1 ", 5));
    printf("  autosave: %s\n", name);
    run(1500, 0, 0);
    CHECK(fd_state() == FD_PAUSED);

    printf("back: Doom's menu is open\n");
    desktop_phone(1, 1, 1);
    run(100, 0, 0);
    WAIT(fd_state() == FD_RUNNING, 3000);
    run(400, 0, 0);
    CHECK(fd_menu_state() == FD_MENU && fd_menu_is_root());
    save(7);

    printf("Quit from Doom's menu: back to the start screen\n");
    tap(PHONE_PAD_UP);   // New Game -> Quit Game
    tap(CROSS);
    CHECK(fd_menu_state() == FD_ASKING);
    save(8);
    tap(CROSS);
    WAIT(L.state == S_START, 3000);
    CHECK(L.rows == 5 && L.sel == 0);   // Resume first
    save(9);

    printf("resume\n");
    tap(CROSS);
    CHECK(L.state == S_PLAY);
    WAIT(fd_state() == FD_RUNNING, 3000);
    run(500, 0, 0);
    CHECK(fd_has_game() && fd_menu_state() == FD_PLAY);

    printf("a damaged save is left alone\n");
    FILE *f = fopen("saves/freedoom1.wad/doomsav3.dsg", "wb");
    fputs("broken", f);
    fclose(f);
    CHECK(!fd_save_ok("saves/freedoom1.wad/doomsav3.dsg", 0));

    desktop_stop();
    CHECK(fd_state() == FD_OFF);
    look();
    printf("test_app: %d checks passed (%d pictures in the last stretch: %.2f ms each, longest %.2f ms)\n", checks, L.paints, L.paint_ms_avg, L.paint_ms_max);
    return 0;
}
