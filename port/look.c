// look.c - see look.h.
#include "look.h"
#include "wads.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int w, h, left, top; uint8_t *rgba; } pic;   // a decoded patch
static pic font[64], skull[2];   // font: '!' .. '_'
static uint8_t flat[64 * 64 * 3];
static int ready, have_flat;

static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int patch(const uint8_t *d, uint32_t len, const uint8_t *pal, pic *out) {
    if (len < 8) return 0;
    int w = d[0] | d[1] << 8, h = d[2] | d[3] << 8;
    if (w <= 0 || h <= 0 || w > 320 || h > 200 || 8 + (uint32_t)w * 4 > len) return 0;
    out->w = w; out->h = h;
    out->left = (int16_t)(d[4] | d[5] << 8); out->top = (int16_t)(d[6] | d[7] << 8);
    out->rgba = calloc((size_t)(w * h), 4);
    if (!out->rgba) return 0;
    for (int x = 0; x < w; x++) {
        uint32_t at = le32(d + 8 + x * 4);
        while (at + 3 <= len && d[at] != 0xff) {
            int top = d[at], count = d[at + 1];
            if (at + 3 + (uint32_t)count > len) break;
            for (int y = 0; y < count && top + y < h; y++) {
                uint8_t *p = out->rgba + ((top + y) * w + x) * 4;
                memcpy(p, pal + d[at + 3 + y] * 3, 3);
                p[3] = 255;
            }
            at += (uint32_t)count + 4;
        }
    }
    return 1;
}

int look_load(const char *path) {
    for (int i = 0; i < 64; i++) { free(font[i].rgba); font[i].rgba = NULL; }
    for (int i = 0; i < 2; i++) { free(skull[i].rgba); skull[i].rgba = NULL; }
    ready = have_flat = 0;
    fd_wad_file *w = fd_wad_open(path);
    uint32_t len;
    uint8_t *pal = w ? fd_wad_read(w, "PLAYPAL", &len) : NULL;
    if (!pal || len < 768) { free(pal); fd_wad_close(w); return 0; }
    int glyphs = 0;
    for (int i = 0; i < 63; i++) {
        char name[9];
        snprintf(name, sizeof name, "STCFN%03d", 33 + i);
        uint8_t *d = fd_wad_read(w, name, &len);
        if (d) glyphs += patch(d, len, pal, &font[i]);
        free(d);
    }
    for (int i = 0; i < 2; i++) {
        uint8_t *d = fd_wad_read(w, i ? "M_SKULL2" : "M_SKULL1", &len);
        if (d) patch(d, len, pal, &skull[i]);
        free(d);
    }
    static const char *const flats[] = {"FLOOR4_8", "CEIL5_1", "FLOOR7_2"};
    for (int k = 0; k < 3 && !have_flat; k++) {
        uint8_t *d = fd_wad_read(w, flats[k], &len);
        if (d && len >= 4096) {
            for (int i = 0; i < 4096; i++) memcpy(flat + i * 3, pal + d[i] * 3, 3);
            have_flat = 1;
        }
        free(d);
    }
    free(pal);
    fd_wad_close(w);
    ready = glyphs >= 58;   // (letters, digits and the usual marks)
    return ready;
}
int look_ready(void) { return ready; }

static inline uint8_t *px(const fs_canvas *c, int x, int y) {
    return x < 0 || y < 0 || x >= FS_W || y >= FS_H ? NULL : c->px + ((size_t)y * FS_W + (size_t)x) * 4;
}
static void put(const fs_canvas *c, const pic *p, int x, int y, int scale) {
    if (!p->rgba) return;
    for (int j = 0; j < p->h * scale; j++)
        for (int i = 0; i < p->w * scale; i++) {
            const uint8_t *s = p->rgba + ((j / scale) * p->w + i / scale) * 4;
            uint8_t *d = s[3] ? px(c, x + i, y + j) : NULL;
            if (d) memcpy(d, s, 3);
        }
}
static const pic *glyph(char ch) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    return ch >= '!' && ch <= '_' && font[ch - '!'].rgba ? &font[ch - '!'] : NULL;
}
int look_text_w(const char *s, int scale) {
    if (!ready) return cv_text_w(s, scale > 2);
    int w = 0;
    for (; *s; s++) { const pic *g = glyph(*s); w += (g ? g->w - 1 : 4) * scale; }   // (one pixel of overlap, as the game)
    return w + scale;
}
int look_text_h(int scale) { return ready ? (font['A' - '!'].h + 1) * scale : cv_text_h(scale > 2); }
void look_text(const fs_canvas *c, int x, int y, const char *s, int scale) {
    if (!ready) { cv_text(c, x, y, s, scale > 2, 0xe8492c); return; }
    for (; *s; s++) {
        const pic *g = glyph(*s);
        if (g) {   // a dark drop shadow first, so it reads on the stone
            for (int j = 0; j < g->h * scale; j++)
                for (int i = 0; i < g->w * scale; i++)
                    if (g->rgba[((j / scale) * g->w + i / scale) * 4 + 3]) {
                        uint8_t *d = px(c, x + i + scale, y + j + scale);
                        if (d) { d[0] /= 4; d[1] /= 4; d[2] /= 4; }
                    }
            put(c, g, x, y, scale);
        }
        x += (g ? g->w - 1 : 4) * scale;
    }
}
void look_back(const fs_canvas *c, int x, int y, int w, int h) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) {
            uint8_t *d = px(c, i, j);
            if (!d) continue;
            if (!have_flat) { d[0] = 0x24; d[1] = 0x20; d[2] = 0x1e; continue; }
            const uint8_t *s = flat + (((j >> 1) & 63) * 64 + ((i >> 1) & 63)) * 3;   // twice the size: the game's pixels
            d[0] = (uint8_t)(s[0] * 2 / 5); d[1] = (uint8_t)(s[1] * 2 / 5); d[2] = (uint8_t)(s[2] * 2 / 5);
        }
}
static void shade(const fs_canvas *c, int x, int y, int w, int h, int mul, int add) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) {
            uint8_t *d = px(c, i, j);
            if (!d) continue;
            for (int k = 0; k < 3; k++) { int v = d[k] * mul / 16 + add; d[k] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
        }
}
void look_panel(const fs_canvas *c, int x, int y, int w, int h, int lit) {
    shade(c, x, y, w, h, lit ? 9 : 6, lit ? 18 : 0);   // darker inside, a warm glow when chosen
    if (lit) shade(c, x + 2, y + 2, w - 4, h - 4, 16, 0), cv_fill(c, x + 2, y + 2, w - 4, h - 4, 0x6a1408, 70);
    shade(c, x, y, w, 2, 4, 0);               // shadow on top and left
    shade(c, x, y, 2, h, 4, 0);
    shade(c, x, y + h - 2, w, 2, 16, 60);     // light on the bottom and right
    shade(c, x + w - 2, y, 2, h, 16, 60);
}
void look_rule(const fs_canvas *c, int y) {
    static const uint32_t rows[] = {0x2c2c2c, 0x8c8c8c, 0xc8c8c8, 0x6c6c6c, 0x3c3c3c, 0x1c1c1c};
    for (int i = 0; i < 6; i++) cv_fill(c, 0, y + i, FS_W, 1, rows[i], 255);
}
void look_skull(const fs_canvas *c, int x, int y, int frame) {
    const pic *p = &skull[frame & 1];
    if (p->rgba) put(c, p, x, y, 1);
    else cv_fill(c, x + 4, y + 4, 10, 10, 0xe8492c, 255);
}

// The controller's buttons, drawn: the face buttons in their own colors on a dark disc, the others as labeled caps
static void disc(const fs_canvas *c, int cx, int cy, int r, uint32_t rgb) {
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++) {
            int d2 = i * i + j * j;
            if (d2 > r * r) continue;
            uint8_t *d = px(c, cx + i, cy + j);
            if (!d) continue;
            int edge = d2 > (r - 2) * (r - 2);
            d[0] = edge ? 0x9a : (uint8_t)(rgb >> 16); d[1] = edge ? 0x9a : (uint8_t)(rgb >> 8); d[2] = edge ? 0x9a : (uint8_t)rgb;
        }
}
static void line(const fs_canvas *c, int x0, int y0, int x1, int y1, int t, uint32_t rgb) {
    int n = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
    for (int s = 0; s <= n; s++) {
        int x = x0 + (x1 - x0) * s / (n ? n : 1), y = y0 + (y1 - y0) * s / (n ? n : 1);
        cv_fill(c, x - t / 2, y - t / 2, t, t, rgb, 255);
    }
}
static int cap(const fs_canvas *c, int x, int y, const char *label) {
    int w = cv_text_w(label, 0) + 14;
    cv_fill(c, x, y + 4, w, 26, 0x9a9a9a, 255);
    cv_fill(c, x + 2, y + 6, w - 4, 22, 0x1a1a1a, 255);
    cv_text(c, x + 7, y + 8, label, 0, 0xf0f0f0);
    return w;
}
int look_button(const fs_canvas *c, int x, int y, int which) {
    int cx = x + 17, cy = y + 17;
    switch (which) {
    case LOOK_CROSS: disc(c, cx, cy, 16, 0x1a1a1a); line(c, cx - 6, cy - 6, cx + 6, cy + 6, 3, 0x7ab4ff); line(c, cx - 6, cy + 6, cx + 6, cy - 6, 3, 0x7ab4ff); return 34;
    case LOOK_SQUARE:
        disc(c, cx, cy, 16, 0x1a1a1a);
        line(c, cx - 6, cy - 6, cx + 6, cy - 6, 3, 0xf08ad0); line(c, cx - 6, cy + 6, cx + 6, cy + 6, 3, 0xf08ad0);
        line(c, cx - 6, cy - 6, cx - 6, cy + 6, 3, 0xf08ad0); line(c, cx + 6, cy - 6, cx + 6, cy + 6, 3, 0xf08ad0);
        return 34;
    case LOOK_TRIANGLE:
        disc(c, cx, cy, 16, 0x1a1a1a);
        line(c, cx, cy - 7, cx - 7, cy + 6, 3, 0x5ee0b0); line(c, cx, cy - 7, cx + 7, cy + 6, 3, 0x5ee0b0); line(c, cx - 7, cy + 6, cx + 7, cy + 6, 3, 0x5ee0b0);
        return 34;
    case LOOK_CIRCLE:
        disc(c, cx, cy, 16, 0x1a1a1a);
        for (int j = -9; j <= 9; j++)   // a ring
            for (int i = -9; i <= 9; i++) { int d2 = i * i + j * j; if (d2 >= 30 && d2 <= 56) cv_fill(c, cx + i, cy + j, 1, 1, 0xff6a6a, 255); }
        return 34;
    case LOOK_DPAD:
        cv_fill(c, x + 11, y + 1, 12, 32, 0x9a9a9a, 255); cv_fill(c, x + 1, y + 11, 32, 12, 0x9a9a9a, 255);
        cv_fill(c, x + 13, y + 3, 8, 28, 0x1a1a1a, 255); cv_fill(c, x + 3, y + 13, 28, 8, 0x1a1a1a, 255);
        return 34;
    case LOOK_L1R1: { int w = cap(c, x, y, "L1"); return w + 4 + cap(c, x + w + 4, y, "R1"); }
    case LOOK_L3: return cap(c, x, y, "L3");
    case LOOK_R3: return cap(c, x, y, "R3");
    }
    return 0;
}
