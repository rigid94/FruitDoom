// look.h - the app's screens in the game's own style, from the game's WAD: its red menu font (STCFN), a stone flat
// for the background, recessed panels like the status bar, and the menu skull. Without those lumps it falls back to
// plain colors and draw.c's letters. FruitDoom, GPL-3.0-or-later.
#pragma once
#include "draw.h"

int look_load(const char *wad);    // 1: the WAD's font and pictures are in use
int look_ready(void);
int look_text_w(const char *s, int scale);
int look_text_h(int scale);
void look_text(const fs_canvas *c, int x, int y, const char *s, int scale);        // upper case, the menu's red
void look_back(const fs_canvas *c, int x, int y, int w, int h);                     // the stone background
void look_panel(const fs_canvas *c, int x, int y, int w, int h, int lit);          // recessed, like the status bar
void look_rule(const fs_canvas *c, int y);                                          // a metal edge across the screen
void look_skull(const fs_canvas *c, int x, int y, int frame);                       // the menu cursor (frame 0 / 1)
enum { LOOK_DPAD, LOOK_CROSS, LOOK_SQUARE, LOOK_TRIANGLE, LOOK_CIRCLE, LOOK_L1R1, LOOK_L3, LOOK_R3 };
int look_button(const fs_canvas *c, int x, int y, int which);                       // a controller button; its width
