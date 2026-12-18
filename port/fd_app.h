// fd_app.h - app.c's hooks for the PC tests (tests/test_app.c), which have no pad of their own on the desktop phone.
#pragma once
#include <stdint.h>
struct fd_app_look { int state, sel, rows, wads, started, circle, sound_out, swapped; char message[400]; double paint_ms_avg, paint_ms_max; int paints; };
void fd_app_pad(uint16_t held, uint16_t pressed, double now);
int fd_app_frame(uint8_t *out);   // the twelve textures as last sent (BC7, slot order); 1 once any was
void fd_app_look(struct fd_app_look *o);
