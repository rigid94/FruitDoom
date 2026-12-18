// pad.c - the controller's buttons as Doom's keys. FruitDoom, GPL-3.0-or-later.
// A button lets go of the key it pressed, also when the menu opened or closed in between, so no key stays stuck and
// the Cross that chose a menu item is not a shot.
#include "fd.h"
#include "../engine/doomkeys.h"

enum { L3 = 1, R3, OPTIONS, UP, RIGHT, DOWN, LEFT, L2, R2, L1, R1, TRIANGLE, CIRCLE, CROSS, SQUARE };   // bit numbers (phone.h)

static int key_for(int b, int showing, int root, int swapped) {
    if (showing == FD_ASKING)
        return b == CROSS ? 'y' : b == CIRCLE || b == OPTIONS ? 'n' : 0;
    if (showing == FD_MESSAGE)
        return b == CROSS || b == CIRCLE || b == OPTIONS ? ' ' : 0;
    switch (b) {
    case UP: return KEY_UPARROW;
    case DOWN: return KEY_DOWNARROW;
    case LEFT: return KEY_LEFTARROW;
    case RIGHT: return KEY_RIGHTARROW;
    case OPTIONS: return KEY_ESCAPE;
    }
    if (showing == FD_MENU)
        return b == CROSS ? KEY_ENTER : b == CIRCLE ? (root ? KEY_ESCAPE : KEY_BACKSPACE) : 0;
    switch (b) {
    case CROSS: return swapped ? KEY_USE : KEY_FIRE;
    case SQUARE: return swapped ? KEY_FIRE : KEY_USE;
    case L1: return KEY_STRAFE_L;
    case R1: return KEY_STRAFE_R;
    case TRIANGLE: return FD_KEY_NEXT;
    case R3: return FD_KEY_PREV;
    case L3: return KEY_TAB;
    case CIRCLE: return KEY_ESCAPE;
    }
    return 0;   // L2 and R2 stay GTA's
}

// One tic. held: down now. pressed: went down since the last tic, also when it is already up again (a short tap still
// counts for one tic).
void fd_pad_step(fd_pad_map *m, uint16_t held, uint16_t pressed, int showing, int root, int swapped, fd_key_fn key, void *arg) {
    uint16_t now = held | pressed;
    for (int b = 1; b < 16; b++) {
        uint16_t bit = (uint16_t)(1u << b);
        if ((m->down & bit) && (!(now & bit) || (pressed & bit))) {
            m->down &= (uint16_t)~bit;
            if (m->key[b]) key(arg, 0, m->key[b]);
        }
    }
    for (int b = 1; b < 16; b++) {
        uint16_t bit = (uint16_t)(1u << b);
        if (!(now & bit)) continue;
        if (!(m->down & bit)) {
            m->down |= bit;
            m->key[b] = (uint8_t)key_for(b, showing, root, swapped);
            m->repeat[b] = 0;
            if (m->key[b]) key(arg, 1, m->key[b]);
            if (m->key[b] && showing != FD_PLAY) return;   // one press at a time: it may change what is showing
        } else if (showing == FD_MENU && b >= UP && b <= LEFT && m->key[b]) {   // the menus' own repeat
            if (++m->repeat[b] >= 14) { m->repeat[b] = 10; key(arg, 1, m->key[b]); }
        }
    }
}
