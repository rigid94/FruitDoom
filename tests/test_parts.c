// The parts on their own: the pad's keys (no stuck keys, no stray shots when the menu opens or closes), save checks,
// and WAD checks (cut-off, add-on, not a WAD at all).
#include "../port/fd.h"
#include "../port/wads.h"
#include "../engine/doomkeys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

static int ev[64][2], n_ev;
static void key(void *arg, int down, int k) { (void)arg; if (n_ev < 64) { ev[n_ev][0] = down; ev[n_ev][1] = k; n_ev++; } }
static int has(int down, int k) { for (int i = 0; i < n_ev; i++) if (ev[i][0] == down && ev[i][1] == k) return 1; return 0; }
#define STEP(held, pressed, showing, root) (n_ev = 0, fd_pad_step(&m, held, pressed, showing, root, swapped, key, NULL))

int main(int argc, char **argv) {
    fd_pad_map m = {0};
    int swapped = 0;
    // playing: turn, run and fire together
    STEP(0x4010 | 0x80 | 0x400, 0x4010 | 0x80 | 0x400, FD_PLAY, 0);
    CHECK(has(1, KEY_FIRE) && has(1, KEY_UPARROW) && has(1, KEY_LEFTARROW) && has(1, KEY_STRAFE_L) && n_ev == 4);
    STEP(0x4010 | 0x80 | 0x400, 0, FD_PLAY, 0);
    CHECK(n_ev == 0);                                     // held: nothing new
    // the menu opens while Cross is held: letting go releases the shot, it doesn't press Enter
    STEP(0x4000, 0, FD_MENU, 1);
    CHECK(has(0, KEY_UPARROW) && has(0, KEY_LEFTARROW) && has(0, KEY_STRAFE_L) && !has(1, KEY_ENTER));
    STEP(0, 0, FD_MENU, 1);
    CHECK(n_ev == 1 && has(0, KEY_FIRE));
    // in the menu: Cross is Enter once per press, Circle is Back (Escape at the top), Square nothing
    STEP(0x4000, 0x4000, FD_MENU, 0);
    CHECK(n_ev == 1 && has(1, KEY_ENTER));
    STEP(0x4000, 0, FD_PLAY, 0);                          // the menu closed under the held Cross: no shot
    CHECK(n_ev == 0);
    STEP(0, 0, FD_PLAY, 0);
    CHECK(n_ev == 1 && has(0, KEY_ENTER));
    STEP(0x2000, 0x2000, FD_MENU, 0); CHECK(has(1, KEY_BACKSPACE));
    STEP(0, 0, FD_MENU, 0);
    STEP(0x2000, 0x2000, FD_MENU, 1); CHECK(has(1, KEY_ESCAPE));
    STEP(0, 0, FD_MENU, 1);
    STEP(0x8000, 0x8000, FD_MENU, 1); CHECK(n_ev == 0);
    STEP(0, 0, FD_MENU, 1);
    // a question: Cross yes, Circle no
    STEP(0x4000, 0x4000, FD_ASKING, 0); CHECK(has(1, 'y'));
    STEP(0, 0, FD_ASKING, 0);
    STEP(0x2000, 0x2000, FD_ASKING, 0); CHECK(has(1, 'n'));
    STEP(0, 0, FD_ASKING, 0);
    // a tap shorter than a tic still counts; a second press while held lets go and presses again
    STEP(0, 0x4000, FD_PLAY, 0); CHECK(has(1, KEY_FIRE));
    STEP(0, 0, FD_PLAY, 0); CHECK(has(0, KEY_FIRE));
    STEP(0x4000, 0x4000, FD_PLAY, 0);
    STEP(0x4000, 0x4000, FD_PLAY, 0); CHECK(n_ev == 2 && has(0, KEY_FIRE) && has(1, KEY_FIRE));
    STEP(0, 0, FD_PLAY, 0);
    // swapped: Square fires, Cross uses; weapons, map; L2 / R2 stay GTA's
    swapped = 1;
    STEP(0x8000 | 0x4000, 0x8000 | 0x4000, FD_PLAY, 0); CHECK(has(1, KEY_FIRE) && has(1, KEY_USE));
    STEP(0, 0, FD_PLAY, 0);
    STEP(0x1000 | 0x4 | 0x2 | 0x300, 0x1000 | 0x4 | 0x2 | 0x300, FD_PLAY, 0);
    CHECK(n_ev == 3 && has(1, FD_KEY_NEXT) && has(1, FD_KEY_PREV) && has(1, KEY_TAB));
    STEP(0, 0, FD_PLAY, 0);
    // menus repeat a held D-pad
    STEP(0x40, 0x40, FD_MENU, 0);
    int repeats = 0;
    for (int i = 0; i < 40; i++) { STEP(0x40, 0, FD_MENU, 0); repeats += has(1, KEY_DOWNARROW); }
    CHECK(repeats >= 5 && repeats <= 10);
    printf("pad ok\n");

    // saves
    const char *dir = argc > 1 ? argv[1] : ".";
    char path[600];
    snprintf(path, sizeof path, "%s/save.dsg", dir);
    FILE *f = fopen(path, "wb");
    char head[40] = "E1M1 0:12 100%";
    memcpy(head + 24, "version 109", 11);
    fwrite(head, 1, 40, f);
    for (int i = 0; i < 1000; i++) fputc(i & 0x7f, f);
    fputc(0x1d, f);
    fclose(f);
    char name[32];
    CHECK(fd_save_ok(path, 109) && !fd_save_ok(path, 110) && fd_save_name(path, name, sizeof name) && !strcmp(name, "E1M1 0:12 100%"));
    f = fopen(path, "r+b"); fseek(f, -1, SEEK_END); fputc(0, f); fclose(f);   // the last byte lost: cut off
    CHECK(!fd_save_ok(path, 109));
    printf("saves ok\n");

    // WADs
    char why[200], title[48];
    const char *wad = argc > 2 ? argv[2] : "freedoom/freedoom1.wad";
    CHECK(fd_wad_check(wad, why, sizeof why, title, sizeof title) && !strcmp(title, "Freedoom: Phase 1"));
    static uint8_t buf[1 << 20];
    f = fopen(wad, "rb"); size_t got = fread(buf, 1, sizeof buf, f); fclose(f);
    CHECK(got == sizeof buf);
    snprintf(path, sizeof path, "%s/cut.wad", dir);
    f = fopen(path, "wb"); fwrite(buf, 1, sizeof buf, f); fclose(f);   // the first MB of 28
    CHECK(!fd_wad_check(path, why, sizeof why, NULL, 0) && strstr(why, "cut off"));
    printf("  cut off: %s\n", why);
    memcpy(buf, "PWAD", 4);
    snprintf(path, sizeof path, "%s/addon.wad", dir);
    f = fopen(path, "wb"); fwrite(buf, 1, 4096, f); fclose(f);
    CHECK(!fd_wad_check(path, why, sizeof why, NULL, 0) && strstr(why, "add-on"));
    printf("  add-on: %s\n", why);
    snprintf(path, sizeof path, "%s/text.wad", dir);
    f = fopen(path, "wb"); fputs("hello, this is not a game at all", f); fclose(f);
    CHECK(!fd_wad_check(path, why, sizeof why, NULL, 0));
    printf("  not a WAD: %s\n", why);
    snprintf(path, sizeof path, "%s/missing.wad", dir);
    CHECK(!fd_wad_check(path, why, sizeof why, NULL, 0));
    fd_wad list[FD_MAX_WADS];
    CHECK(fd_wad_list(dir, list, FD_MAX_WADS) == 0);      // none of the broken ones is offered
    static uint8_t title_rgb[320 * 200 * 3];
    CHECK(fd_wad_title(wad, title_rgb));
    printf("wads ok\ntest_parts: %d checks passed\n", checks);
    return 0;
}
