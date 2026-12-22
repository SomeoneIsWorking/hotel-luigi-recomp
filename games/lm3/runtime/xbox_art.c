/* The Xbox buttons and pad as coloured pictures: drawn once from the vector art of the port-assets repository by the tool
 * that builds the port, scaled here to whatever size a font page or a button picture of the game needs. */
#include <math.h>
#include <stddef.h>
#include "xbox_art.h"
#include "rebind.h"
#if __has_include("gen/xbox_art.h")
#include "gen/xbox_art.h"
#else
#error "runtime/gen/xbox_art.h is missing: build with `python -m tools.hotel build` of the hotel-luigi repository, which draws it from port-assets"
#endif

static const uint8_t ART[] = {
#embed "../../../runtime/gen/xbox_art.bin"
};

typedef struct { int x0, y0, x1, y1; } Ink;

static const uint8_t *pixels(int art) {
    size_t at = 0;
    for (int i = 0; i < art; i++) at += (size_t)xbox_art_side[i] * xbox_art_side[i] * 4;
    return ART + at;
}
static Ink ink_of(int art) {
    const uint8_t *p = pixels(art);
    int n = xbox_art_side[art];
    Ink k = {n, n, 0, 0};
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) if (p[((size_t)y * n + x) * 4 + 3] > 127) {
        k.x0 = x < k.x0 ? x : k.x0; k.x1 = x + 1 > k.x1 ? x + 1 : k.x1;
        k.y0 = y < k.y0 ? y : k.y0; k.y1 = y + 1 > k.y1 ? y + 1 : k.y1;
    }
    return k;
}
void xbox_art_ink(int art, float *w, float *h) {
    Ink k = ink_of(art);
    *w = (float)(k.x1 - k.x0) / xbox_art_side[art];
    *h = (float)(k.y1 - k.y0) / xbox_art_side[art];
}

int xbox_art_button(int p, int by_letter) {
    static const uint8_t place[4] = {XA_face_b, XA_face_a, XA_face_y, XA_face_x}, letter[4] = {XA_face_a, XA_face_b, XA_face_x, XA_face_y};
    switch (p) {
    case RB_L: return XA_lb;
    case RB_R: return XA_rb;
    case RB_ZL: return XA_lt;
    case RB_ZR: return XA_rt;
    case RB_PLUS: return XA_menu;
    case RB_MINUS: return XA_view;
    case RB_STICK_L: return XA_ls;
    case RB_STICK_R: return XA_rs;
    case RB_LEFT: return XA_dpad_left;
    case RB_UP: return XA_dpad_up;
    case RB_RIGHT: return XA_dpad_right;
    case RB_DOWN: return XA_dpad_down;
    default: return (by_letter ? letter : place)[p];
    }
}

/* the mean of the picture over the texel x0..x1, y0..y1 of it: colours weighted by their alpha */
static void sample(const uint8_t *p, int n, float x0, float y0, float x1, float y1, float out[4]) {
    float sum[4] = {0};
    for (int y = (int)floorf(y0); y < y1; y++) for (int x = (int)floorf(x0); x < x1; x++) {
        if (x < 0 || y < 0 || x >= n || y >= n) continue;
        float wx = fminf(x1, x + 1.f) - fmaxf(x0, (float)x), wy = fminf(y1, y + 1.f) - fmaxf(y0, (float)y);
        const uint8_t *t = p + ((size_t)y * n + x) * 4;
        float a = wx * wy * t[3];
        for (int c = 0; c < 3; c++) sum[c] += a * t[c];
        sum[3] += a;
    }
    for (int c = 0; c < 3; c++) out[c] = sum[3] > 0 ? sum[c] / sum[3] : 0;
    out[3] = sum[3] / ((x1 - x0) * (y1 - y0) * 255);
}

void xbox_art_draw(uint8_t *rgba, int w, int h, int art, float cx, float cy, float side) {
    const uint8_t *p = pixels(art);
    int n = xbox_art_side[art];
    Ink k = ink_of(art);
    float step = (float)n / side, mx = (float)(k.x0 + k.x1) / 2, my = (float)(k.y0 + k.y1) / 2;
    int x0 = (int)floorf(cx - (mx - k.x0) / step) - 1, x1 = (int)ceilf(cx + (k.x1 - mx) / step) + 1;
    int y0 = (int)floorf(cy - (my - k.y0) / step) - 1, y1 = (int)ceilf(cy + (k.y1 - my) / step) + 1;
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < h; y++) for (int x = x0 < 0 ? 0 : x0; x < x1 && x < w; x++) {
        float s[4], sx = ((float)x - cx) * step + mx, sy = ((float)y - cy) * step + my;
        sample(p, n, sx, sy, sx + step, sy + step, s);
        if (s[3] <= 0) continue;
        uint8_t *d = rgba + ((size_t)y * w + x) * 4;
        float under = (float)d[3] / 255 * (1 - s[3]), a = s[3] + under;
        for (int c = 0; c < 3; c++) d[c] = (uint8_t)((s[c] * s[3] + (float)d[c] * under) / a + .5f);
        d[3] = (uint8_t)(a * 255 + .5f);
    }
}
