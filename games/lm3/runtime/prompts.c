/* PlayStation / Xbox / keyboard button prompts for Luigi's Mansion 3, no mod needed. The game's prompts are glyphs of its
 * fonts, at Nintendo's private-use code points (SEQ below): white, the shape in alpha, on BC3 pages of 512 or 1024 texels.
 * A font file holds no positions: the game packs the glyphs of the font's description in order, left to right, in rows of
 * its RenderHeight. So a page is known by its hash and by where its first prompt sits (PAGES, the 13 font sets of the one
 * supported dump). When the game makes such a texture (nvn_gl.c tex_initialize) the prompts are painted over in its
 * memory, and again whenever the choice changes: the renderers see an ordinary texture the game has written to. A page
 * that is not in PAGES (a mod's font) stays as it is.
 * Which family: controllers.ini button_prompts (nnpad_button_prompts). The pictures are drawn from plain shapes
 * (prompt_art.h), as large as the game's own; there is no artwork in the repository. The Xbox ones are the coloured
 * pictures of port-assets (xbox_art.h).
 *
 * Face buttons: by position (default layout) Switch A, the right button, is Circle / Xbox B, and so on; Xbox takes the
 * game's own letters, swapped. By printed letter (nnpad_prompts_by_letter) A is the bottom button: the letters are right,
 * but the pictures that show WHERE a button sits (four dots) swap the same way.
 * Keyboard: the keys bound in [keyboard] (the first of a binding), the mouse as a mouse.
 *
 * In the rooms and on dialog buttons the game shows pictures instead: small ASTC 4x4 images with mip levels, one or two
 * buttons each, a dark letter on a shaded cap (ICONS: their hashes and where the letter is). The cap stays; the letter is
 * painted over with the cap's shade and the family's symbol or name is drawn there, every level, as luminance + alpha
 * ASTC blocks (astc_la), or RGBA ones where the cap is coloured (astc_rgba). The level archives bring their own copies
 * (the prompts over what Luigi can use), in ICONS too. The round button floating in a room is a model: its texture has
 * 8x5 blocks and is painted the same way. The Xbox family replaces the whole picture, cap and all, and also the pictures
 * without a letter: sticks, SL / SR (LB / RB), HOME, the four dots with one filled (that button) and the controllers. */
#include <windows.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include "nnpad.h"
#include "rebind.h"
#include "hostrt.h"
#define SS 12                                               /* the game's prompts are 68 texels across: 3.7 subsamples a texel */
#include "prompt_art.h"
#include "tex_decode.h"
#include "xbox_art.h"
#include "art/xbox_art.h"

int nnpad_mouse_cfg(float *sens, int *invert);              /* nnpad_sdl.c */
void nvn_gl_memory_written(uint64_t addr, uint64_t size);
void prompts_tick(void);

#define FMT_BC3 0x44
enum { DOTS = 0, DOT_R, DOT_B, DOT_T, DOT_L, G_A, G_B, G_X, G_Y, G_L, G_R, G_ZL, G_ZR, G_SL, G_SR, G_DPAD, G_UP, G_DOWN, G_LEFT, G_RIGHT,
       G_PLUS, G_MINUS, G_PLUS2, G_MINUS2, G_HOME, G_GOLD, G_STICK, G_STICK_L, G_STICK_R, G_PRESS, G_PRESS_L, G_PRESS_R, G_STICK_UD, G_STICK2, NSEQ, PAD, PAD_FLAT /* pictures only */ };
static const uint16_t SEQ[NSEQ] = {0xe0aa, 0xe0ab, 0xe0ac, 0xe0ad, 0xe0ae, 0xe0e0, 0xe0e1, 0xe0e2, 0xe0e3, 0xe0e4, 0xe0e5, 0xe0e6, 0xe0e7, 0xe0e8, 0xe0e9, 0xe0ea, 0xe0eb,
    0xe0ec, 0xe0ed, 0xe0ee, 0xe0ef, 0xe0f0, 0xe0f1, 0xe0f2, 0xe0f4, 0xe0fc, 0xe100, 0xe101, 0xe102, 0xe103, 0xe104, 0xe105, 0xe115, 0xe116};
/* first: the page's first prompt (an index of SEQ) at x, y; gold: the font has U+E0FC; narrow: its U+E101..E105 are 66 wide,
 * not 72. A font's second page follows its first. */
typedef struct { uint64_t hash; int size, rh, first, x, y, gold, narrow; } Page;
static const Page PAGES[] = {
    {0x7a073b6d4df1c007ull,  512, 97,  0, 137,  97, 0, 1},   /* AlorNormal48, all 13 font sets */
    {0x3dece9435b776130ull,  512, 97, 27,   0,   0, 0, 1},
    {0xd9df57957dffa3a3ull,  512, 88,  0, 124,  88, 1, 1},   /* hanzelbold48, all 13 */
    {0x4e5dc2829b64690full,  512, 88, 26,   0,   0, 1, 1},
    {0x15f2bd7ee70d3563ull,  512, 76,  0, 197, 228, 1, 1},   /* hanzelnormal48, 9 sets */
    {0x89fc14d0832f2d46ull,  512, 76, 18,   0,   0, 1, 1},
    {0x71ebb44794ba2351ull,  512, 65,  0, 253, 325, 0, 1},   /* DFPPOPMix-W448 */
    {0xa2f6973d790256f4ull,  512, 65, 10,   0,   0, 0, 1},
    {0xafd400962c196f34ull,  512, 67,  0,  65, 335, 1, 1},   /* dfpsogei-w748 */
    {0x93de23f7e3906256ull,  512, 67, 13,   0,   0, 1, 1},
    {0x66b4cff4d264e07bull,  512, 65,  0, 327, 325, 1, 1},   /* dfpsogei-w948 */
    {0x2bf11810bbbd6be9ull,  512, 65,  9,   0,   0, 1, 1},
    {0xc9a3fc578e719bd0ull,  512, 65,  0,   0, 195, 1, 0},   /* KoreanNGLR248 */
    {0xd551179cf49bd0a0ull,  512, 65, 28,   0,   0, 1, 0},
    {0x8a1570f125f49115ull,  512, 65,  0, 155, 130, 1, 0},   /* KoreanUJSNR48 */
    {0xf024c0b2c2da9facull,  512, 65, 32,   0,   0, 1, 0},
    {0x775cdd9bd67b4843ull, 1024, 77,  0, 707, 924, 1, 0},   /* DFHuaYiW4B548 */
    {0xab6675d9282ec940ull, 1024, 77,  4,   0,   0, 1, 0},
    {0xef212ac5bfe9d3dbull, 1024, 77,  0, 650, 308, 1, 0},   /* DFPZongYiW7-GB48 */
    {0x8ae9eb65fd5372e1ull, 1024, 77,  0,   0, 308, 1, 0},   /* DFYuanGB-W548 */
    {0x535a1dfe43227d02ull, 1024, 76,  0, 651, 304, 1, 0},   /* DFZongYiW5B548 */
};
static const Page *font_of(const Page *p) { return p->first ? p - 1 : p; }

typedef struct { int x, y, w; } Cell;                       /* w 0: not on this page */
typedef struct {
    const Page *p;
    uint8_t *mem, *orig, *shown;                            /* the texture's memory; the game's own blocks; what we left there */
    uint8_t *rgba, *was, *touched;                          /* while painting: the page, the game's page, the blocks to encode */
    Cell cell[NSEQ];
} Live;
enum { LIVE_MAX = 16 };
static Live g_live[LIVE_MAX];
static SRWLOCK g_lock = SRWLOCK_INIT;
static int g_family = 1, g_dirty, g_dirty_pages;            /* dirty: a page or a picture came since the last paint; dirty_pages: a page */
static uint64_t g_sig = 1;                                 /* prompts_tick's, of the game's own */

static size_t bytes_of(const Page *p) { return (size_t)p->size * p->size; }      /* BC3: a byte a texel */
static void cells_of(Live *l) {
    const Page *p = l->p;
    int x = p->x, y = p->y;
    for (int i = p->first; i < NSEQ; i++) {
        if (i == G_GOLD && !p->gold) continue;
        int w = p->narrow && i >= G_STICK_L && i <= G_PRESS_R ? 66 : 72;
        if (x + w > p->size) { x = 0; y += p->rh; if (y + p->rh > p->size) break; }
        l->cell[i] = (Cell){x, y, w};
        x += w;
    }
}
/* the live page of the same font that holds this glyph */
static Live *page_with(const Live *of, int g) {
    for (Live *l = g_live; l < g_live + LIVE_MAX; l++) if (l->mem && l->rgba && font_of(l->p) == font_of(of->p) && l->cell[g].w) return l;
    return NULL;
}
static void touch(Live *l, Cell c) {
    int n = l->p->size / 4;
    for (int by = c.y / 4; by <= (c.y + l->p->rh - 1) / 4; by++) for (int bx = c.x / 4; bx <= (c.x + c.w - 1) / 4; bx++) l->touched[by * n + bx] = 1;
}
/* where the game's glyph has ink: 0 = nowhere */
static int ink(const Live *l, int g, float *cx, float *cy, float *d) {
    Cell c = l->cell[g];
    int x0 = c.w, x1 = -1, y0 = l->p->rh, y1 = -1;
    for (int y = 0; y < l->p->rh; y++) for (int x = 0; x < c.w; x++) if (l->was[((size_t)(c.y + y) * l->p->size + c.x + x) * 4 + 3] > 127) {
        x0 = x < x0 ? x : x0; x1 = x > x1 ? x : x1; y0 = y < y0 ? y : y0; y1 = y > y1 ? y : y1;
    }
    if (x1 < 0) return 0;
    *cx = (x0 + x1 + 1) / 2.f; *cy = (y0 + y1 + 1) / 2.f;
    *d = (float)(x1 - x0 > y1 - y0 ? x1 - x0 + 1 : y1 - y0 + 1);
    return 1;
}
/* s, a picture of prompt_art.h, in place of glyph g on every page that has it: its disc as large as the game's A, on the
 * line of A (a font's stick glyphs are small and high), as far as the cell lets it */
static void draw(int g, const uint8_t *s) {
    int sx0 = S, sx1 = -1, sy0 = S, sy1 = -1;
    for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) if (s[j * S + i]) { sx0 = i < sx0 ? i : sx0; sx1 = i > sx1 ? i : sx1; sy0 = j < sy0 ? j : sy0; sy1 = j > sy1 ? j : sy1; }
    if (sx1 < 0) return;
    for (Live *l = g_live; l < g_live + LIVE_MAX; l++) {
        Cell c = l->cell[g];
        float cx, cy, d, ax, ay, ad;
        if (!l->mem || !l->rgba || !c.w || !ink(l, g, &cx, &cy, &d)) continue;
        Live *a = page_with(l, G_A);
        if (a && ink(a, G_A, &ax, &ay, &ad)) { cy = ay; d = ad; }
        float k = d / 21, half_w = (sx1 - sx0 + 1) / (2.f * SS), half_h = (sy1 - sy0 + 1) / (2.f * SS), rh = (float)l->p->rh;      /* texels a unit of the art: its disc is 21 */
        if (k * half_w * 2 > c.w - 6) k = (c.w - 6) / (half_w * 2);
        if (k * half_h * 2 > rh - 2) k = (rh - 2) / (half_h * 2);
        float mx = (sx0 + sx1 + 1) / (2.f * SS), my = (sy0 + sy1 + 1) / (2.f * SS);      /* the picture's middle goes to cx, cy, inside the cell */
        cx = cx < k * half_w + 1 ? k * half_w + 1 : cx > c.w - 1 - k * half_w ? c.w - 1 - k * half_w : cx;
        cy = cy < k * half_h + 1 ? k * half_h + 1 : cy > rh - 1 - k * half_h ? rh - 1 - k * half_h : cy;
        for (int y = 0; y < l->p->rh; y++) for (int x = 0; x < c.w; x++) {
            int i0 = (int)floorf(((x - cx) / k + mx) * SS + .5f), i1 = (int)floorf(((x + 1 - cx) / k + mx) * SS + .5f);
            int j0 = (int)floorf(((y - cy) / k + my) * SS + .5f), j1 = (int)floorf(((y + 1 - cy) / k + my) * SS + .5f), n = 0;
            if (i1 <= i0) i1 = i0 + 1;
            if (j1 <= j0) j1 = j0 + 1;
            for (int j = j0; j < j1; j++) for (int i = i0; i < i1; i++) n += i >= 0 && i < S && j >= 0 && j < S && s[j * S + i];
            uint8_t *px = l->rgba + ((size_t)(c.y + y) * l->p->size + c.x + x) * 4;
            px[0] = px[1] = px[2] = 255; px[3] = (uint8_t)(n * 255 / ((i1 - i0) * (j1 - j0)));
        }
        touch(l, c);
    }
}
/* the coloured picture `art` in place of glyph g, a face button as large as the game's A */
static void draw_art(int g, int art) {
    for (Live *l = g_live; l < g_live + LIVE_MAX; l++) {
        Cell c = l->cell[g];
        float cx, cy, d, ax, ay, ad, iw, ih;
        if (!l->mem || !l->rgba || !c.w || !ink(l, g, &cx, &cy, &d)) continue;
        Live *a = page_with(l, G_A);
        if (a && ink(a, G_A, &ax, &ay, &ad)) { cy = ay; d = ad; }
        xbox_art_ink(art, &iw, &ih);
        float side = d / (iw > ih ? iw : ih), rh = (float)l->p->rh;
        if (side * iw > c.w - 2) side = (c.w - 2) / iw;
        if (side * ih > rh - 2) side = (rh - 2) / ih;
        float hw = side * iw / 2 + 1, hh = side * ih / 2 + 1;
        cx = cx < hw ? hw : cx > c.w - hw ? c.w - hw : cx;
        cy = cy < hh ? hh : cy > rh - hh ? rh - hh : cy;
        for (int y = 0; y < l->p->rh; y++) memset(l->rgba + ((size_t)(c.y + y) * l->p->size + c.x) * 4, 0, (size_t)c.w * 4);
        xbox_art_draw(l->rgba, l->p->size, l->p->size, art, c.x + cx, c.y + cy, side);
        for (int y = 0; y < l->p->rh; y++) for (int x = 0; x < c.w; x++) {      /* a font page holds linear colour, the art sRGB */
            uint8_t *px = l->rgba + ((size_t)(c.y + y) * l->p->size + c.x + x) * 4;
            for (int k = 0; k < 3; k++) px[k] = (uint8_t)(powf((float)px[k] / 255, 2.2f) * 255 + .5f);
        }
        touch(l, c);
    }
}
/* the game's own glyph `from` in place of glyph g */
static void copy(int g, int from) {
    for (Live *l = g_live; l < g_live + LIVE_MAX; l++) {
        Cell c = l->cell[g];
        Live *f = l->mem && l->rgba && c.w ? page_with(l, from) : NULL;
        if (!f || f->cell[from].w != c.w) continue;
        for (int y = 0; y < l->p->rh; y++)
            memcpy(l->rgba + ((size_t)(c.y + y) * l->p->size + c.x) * 4, f->was + ((size_t)(f->cell[from].y + y) * f->p->size + f->cell[from].x) * 4, (size_t)c.w * 4);
        touch(l, c);
    }
}

/* the name of a virtual key on a keycap, as in [keyboard]; 0 (unbound) = "" */
static void key_label(int vk, char *out) {
    static const struct { int vk; const char *s; } name[] = {{0x05, "M4"}, {0x06, "M5"}, {0x08, "BKS"}, {0x09, "TAB"}, {0x0d, "ENT"}, {0x10, "SFT"},
        {0x11, "CTL"}, {0x12, "ALT"}, {0x14, "CAP"}, {0x1b, "ESC"}, {0x20, "SPC"}, {0x21, "PGU"}, {0x22, "PGD"}, {0x23, "END"}, {0x24, "HOM"},
        {0x25, "LFT"}, {0x26, "UP"}, {0x27, "RGT"}, {0x28, "DWN"}, {0x2d, "INS"}, {0x2e, "DEL"}, {0x6a, "N*"}, {0x6b, "N+"}, {0x6d, "N-"},
        {0x6e, "N."}, {0x6f, "N/"}, {0xa0, "SFT"}, {0xa1, "SFT"}, {0xa2, "CTL"}, {0xa3, "CTL"}, {0xa4, "ALT"}, {0xa5, "ALT"},
        {0xbb, "+"}, {0xbc, ","}, {0xbd, "-"}, {0xbe, "."}, {0xbf, "/"}};
    out[0] = 0;
    if (!vk) return;
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) { out[0] = (char)vk; out[1] = 0; return; }
    if (vk >= 0x60 && vk <= 0x69) { snprintf(out, 4, "N%d", vk - 0x60); return; }
    if (vk >= 0x70 && vk <= 0x7b) { snprintf(out, 4, "F%d", vk - 0x6f); return; }
    for (size_t i = 0; i < sizeof name / sizeof name[0]; i++) if (name[i].vk == vk) { strcpy(out, name[i].s); return; }
    snprintf(out, 4, "%02X", vk & 0xff);
}
static int bound(int idx) { int v = nnpad_kb_vk(idx); return v & 0xff ? v & 0xff : v >> 8 & 0xff; }
static void key(uint8_t *s, int idx) {
    int vk = bound(idx);
    char t[4];
    if (vk == 1 || vk == 2) { mouse(s, vk); return; }
    if (vk == 4) { mouse(s, 3); return; }
    key_label(vk, t);
    keycap(s, t);
}
static void keys(uint8_t *s, int first) {                   /* the first letters of four keys, up left down right: "WASD" */
    char t[5] = "", l[4];
    for (int i = 0; i < 4; i++) { key_label(bound(first + (int[]){1, 0, 3, 2}[i]), l); t[i] = l[0] ? l[0] : ' '; }
    keycap(s, t);
}

static const uint8_t g_pro_glyph[16] = {G_A, G_B, G_X, G_Y, G_PRESS_L, G_PRESS_R, G_L, G_R, G_ZL, G_ZR, G_PLUS, G_MINUS, G_LEFT, G_UP, G_RIGHT, G_DOWN};
/* the Xbox picture for glyph g; -1 = the game's own stays */
static int xbox_art_of(int g, int by_letter, const uint8_t *rb) {
    int b = -1;
    switch (g) {
    case DOT_R: b = RB_A; break;
    case DOT_B: b = RB_B; break;
    case DOT_T: b = RB_X; break;
    case DOT_L: b = RB_Y; break;
    case G_PLUS2: b = RB_PLUS; break;
    case G_MINUS2: b = RB_MINUS; break;
    case G_SL: return XA_lb;
    case G_SR: return XA_rb;
    case G_DPAD: return XA_dpad;
    case G_HOME: return XA_guide;
    case G_STICK: return XA_stick;
    case G_STICK_L: return XA_stick_l;
    case G_STICK_R: return XA_stick_r;
    case G_PRESS: return XA_stick_press;
    case G_STICK_UD: return XA_stick_vertical;
    case G_STICK2: return XA_ls_vertical;
    case PAD: return XA_gamepad_front;
    case PAD_FLAT: return XA_gamepad_flat;
    default:
        for (int k = 0; k < 16; k++) if (g_pro_glyph[k] == g) b = k;
    }
    return b < 0 ? -1 : xbox_art_button(rb ? rb_physical_of(rb, b) : b, by_letter);
}
static void paint_pad_glyph(uint8_t *s, int g, int p, int family, int by_letter) {
    typedef void Face(uint8_t *);
    if (family == 1) {
        if (p == 0 && by_letter) p = 1; else if (p == 1 && by_letter) p = 0;
        if (g != g_pro_glyph[p]) copy(g, g_pro_glyph[p]);
        return;
    }
    if (family == 2) {
        if (p < 4) {
            Face *f[4] = {by_letter ? ps_cross : ps_circle, by_letter ? ps_circle : ps_cross, by_letter ? ps_square : ps_triangle, by_letter ? ps_triangle : ps_square};
            memset(s, 0, S * S); f[p](s); draw(g, s);
        } else if (p == RB_L || p == RB_R) { memset(s, 0, S * S); bumper(s, p == RB_L ? "L1" : "R1"); draw(g, s); }
        else if (p == RB_ZL || p == RB_ZR) { memset(s, 0, S * S); trigger(s, p == RB_ZL ? "L2" : "R2"); draw(g, s); }
        else if (p == RB_PLUS) { memset(s, 0, S * S); bars_across(s); draw(g, s); }
        else if (p == RB_MINUS) { memset(s, 0, S * S); bars_up(s); draw(g, s); }
        else if (g != g_pro_glyph[p]) copy(g, g_pro_glyph[p]);
    }
}
/* every live page from the game's own blocks: family 2 playstation, 3 xbox, 4 keyboard; else as the game made it */
static void paint(int family, int by_letter, const uint8_t *rb) {
    uint8_t *s = malloc(S * S);
    for (Live *l = g_live; l < g_live + LIVE_MAX; l++) {
        if (!l->mem) continue;
        size_t n = bytes_of(l->p);
        int blocks = l->p->size / 4;
        memcpy(l->shown, l->orig, n);
        l->rgba = family > 1 || rb ? malloc(n * 4 * 2 + n / 16) : NULL;
        if (!l->rgba) continue;
        l->was = l->rgba + n * 4; l->touched = l->was + n * 4;
        tex_bl_to_linear(l->rgba, l->orig, blocks * 16, blocks, 1, tex_rule_block_height_log2(blocks), 0);      /* its blocks in rows, for the decode */
        tex_decode_rgba8(FMT_BC3, l->rgba, l->p->size, l->p->size, l->was);
        memcpy(l->rgba, l->was, n * 4);
        memset(l->touched, 0, n / 16);
    }
    #define PIC(g, picture) (memset(s, 0, S * S), picture, draw(g, s))
    if (!s) family = 1, by_letter = 0, rb = NULL;
    if (family == 4) {
        static const int pad[][2] = {{G_A, 0}, {G_B, 1}, {G_X, 2}, {G_Y, 3}, {DOT_R, 0}, {DOT_B, 1}, {DOT_T, 2}, {DOT_L, 3}, {G_PRESS_L, 4}, {G_PRESS_R, 5}, {G_L, 6}, {G_R, 7},
            {G_ZL, 8}, {G_ZR, 9}, {G_PLUS, 10}, {G_PLUS2, 10}, {G_MINUS, 11}, {G_MINUS2, 11}, {G_LEFT, 12}, {G_UP, 13}, {G_RIGHT, 14}, {G_DOWN, 15}};
        for (size_t i = 0; i < sizeof pad / sizeof pad[0]; i++) PIC(pad[i][0], key(s, pad[i][1]));
        PIC(G_DPAD, keys(s, 12));
        PIC(G_STICK_L, keys(s, 16));
        PIC(G_STICK_R, nnpad_mouse_cfg(NULL, NULL) ? mouse(s, 0) : keys(s, 20));
    } else if (family == 3) {
        for (int g = DOT_R; g < NSEQ; g++) { int art = xbox_art_of(g, by_letter, rb); if (art >= 0) draw_art(g, art); }
    } else if (family == 1 || family == 2) {
        for (int b = 0; b < 16; b++) {
            int p = rb ? rb_physical_of(rb, b) : b;
            paint_pad_glyph(s, g_pro_glyph[b], p, family, by_letter);
            if (b == RB_PLUS) paint_pad_glyph(s, G_PLUS2, p, family, by_letter);
            if (b == RB_MINUS) paint_pad_glyph(s, G_MINUS2, p, family, by_letter);
        }
        static const int dots[4] = {DOT_R, DOT_B, DOT_T, DOT_L};
        for (int b = 0; b < 4; b++) {
            int p = rb ? rb_physical_of(rb, b) : b;
            if (p < 4) {
                if (by_letter && p < 2) p ^= 1;
                if (by_letter && p >= 2) p ^= 1;
                if (p != b) copy(dots[b], dots[p]);
            }
        }
    }
    free(s);
    for (Live *l = g_live; l < g_live + LIVE_MAX; l++) {
        if (!l->mem) continue;
        size_t n = bytes_of(l->p);
        int size = l->p->size, blocks = size / 4, bh = tex_rule_block_height_log2(blocks);
        for (int by = 0; l->rgba && by < blocks; by++) for (int bx = 0; bx < blocks; bx++) if (l->touched[by * blocks + bx]) {
            uint8_t px[64];
            for (int y = 0; y < 4; y++) memcpy(px + y * 16, l->rgba + ((size_t)(by * 4 + y) * size + bx * 4) * 4, 16);
            tex_encode_bc3(px, 4, 4, l->shown + tex_bl_offset(bx * 16, by, 0, blocks * 16, blocks, bh, 0));
        }
        free(l->rgba); l->rgba = NULL;
        memcpy(l->mem, l->shown, n);                /* the renderers are told after the copy is complete, so they cannot keep half of it */
        nvn_gl_memory_written((uint64_t)(uintptr_t)l->mem, n);
    }
}

/* ---------------------------------------------------------------- the buttons that are pictures */
#define FMT_ASTC4 0x87
#define FMT_ASTC66 0x8b                               /* 6x6: the flat R alone */
#define FMT_ASTC85 0x8c                               /* 8x5 texels a block: what the button models wear */
typedef struct { uint64_t hash; uint8_t g; uint16_t x, y, w, h; uint8_t cut; } Icon;      /* the letter's box; cut: the symbol is a hole in a white disc, or CAP: the box is a cap's, and what is around it stays */
enum { CAP = 2 };
static const Icon ICONS[] = {                               /* the entries of one picture follow each other */
    {0x06ffb48253c64b6eull, G_Y, 21, 19, 20, 28, 0},
    {0x110fa4f6150eeba1ull, G_ZL, 16, 23, 32, 22, 0},
    {0x29e3cfb888e1fa74ull, G_PLUS, 16, 16, 32, 32, 1},
    {0x2c9b06afafd95a0cull, G_B, 20, 17, 26, 28, 0},
    {0x3d723ea118afe615ull, G_ZR, 15, 23, 35, 23, 0},
    {0x51c7827dffdf48deull, G_L, 21, 17, 19, 29, 0},
    {0x63b1add11b8b6cecull, G_A, 17, 16, 29, 31, 0},
    {0x8d9abb1d6af23e93ull, G_X, 18, 18, 28, 27, 0},
    {0x99ed12cbe733e6f9ull, G_MINUS, 16, 16, 32, 32, 1},
    {0xa3156c54b8131a61ull, G_X, 19, 14, 27, 28, 0},
    {0xa3daadea0789d2beull, G_A, 19, 17, 25, 27, 0},
    {0xb6fba4e09c2bfbf6ull, G_A, 21, 19, 22, 25, 0},
    {0xb750fb0a60e39214ull, G_ZR, 14, 26, 35, 18, 0},
    {0xddbac903937c712dull, G_ZR, 14, 18, 35, 18, 0},
    {0xf0b15025669b8505ull, G_A, 22, 20, 19, 21, 0},
    {0x7185d291b97d43dcull, G_ZR, 27, 52, 71, 37, 0},
    {0xa15e384387c2c1bbull, G_ZR, 27, 36, 71, 37, 0},
    {0xc4c00a35bdb769cdull, G_ZL, 15, 19, 28, 17, 0},
    {0xc4c00a35bdb769cdull, G_ZR, 85, 19, 31, 17, 0},
    {0xc4c00a35bdb769cdull, G_ZL, 16, 91, 28, 16, 0},
    {0xc4c00a35bdb769cdull, G_ZR, 84, 91, 31, 16, 0},
    {0xccaee50316dd20b8ull, G_ZL, 37, 52, 64, 37, 0},
    {0xceec63d09a72089dull, G_ZL, 37, 36, 64, 37, 0},
    {0x1bb4596939ef7fc8ull, G_A, 19, 12, 25, 27, 0},
    {0x1bb4596939ef7fc8ull, G_A, 86, 28, 19, 21, 0},
    {0x69dbb3c01f7c2ff5ull, G_ZR, 14, 17, 35, 18, 0},
    {0x69dbb3c01f7c2ff5ull, G_ZR, 79, 24, 35, 18, 0},
    {0xc27171f7f4a24923ull, G_X, 19, 14, 27, 28, 0},
    {0xc27171f7f4a24923ull, G_X, 86, 31, 20, 20, 0},
    {0xc757c1e66b8f892bull, G_ZL, 17, 21, 32, 18, 0},
    {0xc757c1e66b8f892bull, G_ZR, 80, 21, 35, 18, 0},
    {0xccf9faeae1859cdaull, G_Y, 21, 13, 23, 29, 0},
    {0xccf9faeae1859cdaull, G_Y, 88, 29, 17, 21, 0},
    {0xd938fc0b76712c0eull, G_ZL, 19, 17, 32, 18, 0},
    {0xd938fc0b76712c0eull, G_ZL, 84, 25, 32, 18, 0},
    {0x17c28e08ebe051adull, G_A, 74, 46, 104, 111, 0},
    {0x76d20b5feb0ada12ull, G_A, 74, 68, 106, 113, 0},
    {0x8d42666c8c512a29ull, G_A, 37, 23, 52, 55, 0},      /* from here: the pictures of the level archives */
    {0x8d620f5c51278930ull, G_A, 37, 34, 52, 55, 0},
    {0x0fc5194d1a2c0cd7ull, G_ZR, 14, 26, 35, 18, 0},
    {0x15b5e161f11d2065ull, G_A, 18, 17, 28, 28, 0},
    {0x24ef2c2c6b831f43ull, G_ZL, 19, 26, 32, 18, 0},
    {0x27c218fa072243eeull, G_ZL, 19, 18, 32, 18, 0},
    {0x33ce2228aac199d1ull, G_ZR, 14, 18, 35, 18, 0},
    {0x474c5ec804e2b421ull, G_ZL, 19, 18, 32, 18, 0},
    {0x8c2b150b9859cab6ull, G_ZL, 19, 26, 32, 18, 0},
    {0xb9c258a73d15e624ull, G_X, 19, 19, 27, 28, 0},
    {0xd4d32f36697b95ebull, G_A, 19, 12, 25, 27, 0},
    {0xf4e2f4a62bfac064ull, G_A, 173, 154, 171, 183, 0},      /* the round button model over what Luigi can use, and while he pulls (8x5 blocks) */
    {0xf54b1bbe63dcdf85ull, G_A, 38, 34, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 166, 34, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 294, 34, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 422, 34, 50, 54, 0},      /* 512 x 512, coloured: A filling up with green while it is held, 16 steps */
    {0xf54b1bbe63dcdf85ull, G_A, 38, 162, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 166, 162, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 294, 162, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 422, 162, 50, 54, 0},
    {0xf54b1bbe63dcdf85ull, G_A, 38, 290, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 166, 290, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 294, 290, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 422, 290, 50, 54, 0},
    {0xf54b1bbe63dcdf85ull, G_A, 38, 418, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 166, 418, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 294, 418, 50, 54, 0}, {0xf54b1bbe63dcdf85ull, G_A, 422, 418, 50, 54, 0},
    /* the Switch's own pictures, for the Xbox family only: a picture of its own art in place of the whole one (w 0) */
    {0xa442bdabdd2319b2ull, G_R, 20, 17, 25, 29, 0},
    {0x17ba5b9584b634ddull, G_UP, 0, 0, 0, 0, 0},
    {0x8b31c21feb3145bcull, G_SL, 0, 0, 0, 0, 0}, {0x017df41724bfb187ull, G_SL, 0, 0, 0, 0, 0}, {0xefcf5b16130edc73ull, G_SL, 0, 0, 0, 0, 0},
    {0x39354f3acfd806c2ull, G_SR, 0, 0, 0, 0, 0}, {0x4ac7cc7305f0f29bull, G_SR, 0, 0, 0, 0, 0}, {0xaceddacecffd6f26ull, G_SR, 0, 0, 0, 0, 0},
    {0x4294523390939d15ull, G_STICK, 0, 0, 0, 0, 0}, {0xce074715bc5ba757ull, G_STICK_L, 0, 0, 0, 0, 0},
    {0x4a1d0745cdb59296ull, G_STICK_L, 38, 40, 92, 92, CAP}, {0x4a1d0745cdb59296ull, G_STICK_L, 208, 0, 92, 92, CAP}, {0x4a1d0745cdb59296ull, G_STICK_L, 406, 7, 92, 92, CAP}, {0x4a1d0745cdb59296ull, G_STICK_L, 80, 209, 92, 92, CAP}, {0x4a1d0745cdb59296ull, G_STICK_L, 240, 236, 92, 92, CAP},      /* 512 x 512: the stick held each way */
    {0x4a1d0745cdb59296ull, G_STICK_L, 378, 250, 92, 92, CAP}, {0x4a1d0745cdb59296ull, G_STICK_L, 3, 404, 92, 92, CAP}, {0x4a1d0745cdb59296ull, G_STICK_L, 167, 379, 92, 92, CAP}, {0x4a1d0745cdb59296ull, G_STICK_L, 344, 351, 92, 92, CAP},
    {0x17184702404f96c2ull, G_PRESS, 0, 0, 0, 0, 0}, {0xc070c5480853c600ull, G_PRESS_R, 0, 0, 0, 0, 0},
    {0xea7517269e7b3bfdull, G_HOME, 0, 0, 0, 0, 0},
    {0x751724b07226e810ull, DOT_R, 0, 0, 0, 0, 0}, {0xb5fae7027f60fdb2ull, DOT_R, 0, 0, 0, 0, 0}, {0xefda1f1e98548ca1ull, DOT_R, 0, 0, 0, 0, 0},
    {0x90e0cb01efcf89fdull, DOT_L, 0, 0, 0, 0, 0}, {0xc3e762ee636d2a57ull, DOT_L, 0, 0, 0, 0, 0},
    {0x89796effdd3dfa24ull, PAD, 0, 0, 0, 0, 0}, {0x4c3c984dc170931full, PAD, 0, 0, 0, 0, 0}, {0xdb9d6631d587d486ull, PAD, 0, 0, 0, 0, 0},      /* Pro Controller, Joy-Con in the grip, a pair, */
    {0x0e4e415c3b2a2ec9ull, PAD, 0, 0, 0, 0, 0}, {0xa7021e979cabb8a9ull, PAD, 0, 0, 0, 0, 0}, {0x2a33b9ea7e76ac82ull, PAD, 0, 0, 0, 0, 0},      /* one half each, on the console */
    {0xf11e4c4222a0ebe5ull, PAD_FLAT, 0, 0, 0, 0, 0}, {0xe1e5b3d6ea5cb60bull, PAD_FLAT, 0, 0, 0, 0, 0}, {0xdd6671204d637f1dull, PAD_FLAT, 0, 0, 0, 0, 0},      /* the same as white shapes */
    {0x683e4b3568b14382ull, PAD_FLAT, 0, 0, 0, 0, 0}, {0xde35f7bdd96aa447ull, PAD_FLAT, 0, 0, 0, 0, 0},
    {0x8db8cc1815b20f50ull, PAD_FLAT, 0, 0, 0, 0, 0}, {0xc9551006f8b96138ull, PAD_FLAT, 0, 0, 0, 0, 0},
};
#define ICON_N (sizeof ICONS / sizeof ICONS[0])
typedef struct { const Icon *first; uint8_t *mem, *orig, *shown; TexLayout L; int done; } LiveIcon;      /* done: painted for the family in use */
enum { ICON_MAX = 96 };
static LiveIcon g_icon[ICON_MAX];

/* 4x4 texels (RGBA, grey) as one ASTC block: one partition, luminance + alpha endpoints of 8 bits, 16 weights of 3 bits */
static void astc_la(const uint8_t *px, uint8_t *out) {
    int a = 0, b = 0, best = 0;
    for (int i = 0; i < 16; i++) for (int j = i + 1; j < 16; j++) {      /* the two texels farthest apart are the endpoints */
        int dl = px[i * 4] - px[j * 4], da = px[i * 4 + 3] - px[j * 4 + 3], d = dl * dl + da * da;
        if (d > best) { best = d; a = i; b = j; }
    }
    int l0 = px[a * 4], a0 = px[a * 4 + 3], dl = px[b * 4] - l0, da = px[b * 4 + 3] - a0;
    uint64_t lo = 0x53 | 4ull << 13 | (uint64_t)l0 << 17 | (uint64_t)px[b * 4] << 25 | (uint64_t)a0 << 33 | (uint64_t)px[b * 4 + 3] << 41, hi = 0;
    for (int i = 0; i < 16; i++) {
        int t = best ? ((px[i * 4] - l0) * dl + (px[i * 4 + 3] - a0) * da) * 14 / best : 0, q = t < 0 ? 0 : t > 13 ? 7 : (t + 1) / 2;
        for (int k = 0; k < 3; k++) if (q >> k & 1) hi |= 1ull << (63 - (i * 3 + k));      /* weights come from the block's end, backwards */
    }
    memcpy(out, &lo, 8); memcpy(out + 8, &hi, 8);
}
/* a grey block where an outline meets a clear edge: luminance and alpha with 16 weights of 2 bits each, so the outline stays dark */
static void astc_la_edge(const uint8_t *px, uint8_t *out) {
    int lo[2] = {255, 255}, hi[2] = {0, 0};
    for (int i = 0; i < 16; i++) {
        int v[2] = {px[i * 4], px[i * 4 + 3]};
        for (int c = v[1] ? 0 : 1; c < 2; c++) { lo[c] = v[c] < lo[c] ? v[c] : lo[c]; hi[c] = v[c] > hi[c] ? v[c] : hi[c]; }      /* a clear texel has no shade */
    }
    if (hi[0] < lo[0]) lo[0] = hi[0] = 0;
    uint64_t head = 0x442 | 4ull << 13 | (uint64_t)lo[0] << 17 | (uint64_t)hi[0] << 25 | (uint64_t)lo[1] << 33 | (uint64_t)hi[1] << 41 | 3ull << 62, weights = 0;
    for (int i = 0; i < 16; i++) for (int c = 0; c < 2; c++) {
        int d = hi[c] > lo[c] ? hi[c] - lo[c] : 1, q = ((px[i * 4 + c * 3] - lo[c]) * 6 / d + 1) / 2;
        q = q < 0 ? 0 : q > 3 ? 3 : q;
        for (int k = 0; k < 2; k++) if (q >> k & 1) weights |= 1ull << (63 - (i * 4 + c * 2 + k));
    }
    memcpy(out, &head, 8); memcpy(out + 8, &weights, 8);
}
/* five weights of three steps as the byte ASTC packs them in: the inverse of its trit decoding */
static uint8_t trits(const uint8_t t[5]) {
    for (int T = 0; T < 256; T++) {
        int c, t0, t1, t2, t3, t4;
        if ((T >> 2 & 7) == 7) { c = (T >> 5 & 7) << 2 | (T & 3); t4 = t3 = 2; }
        else { c = T & 31; if ((T >> 5 & 3) == 3) { t4 = 2; t3 = T >> 7; } else { t4 = T >> 7; t3 = T >> 5 & 3; } }
        if ((c & 3) == 3) { t2 = 2; t1 = c >> 4; t0 = (c >> 3 & 1) << 1 | ((c >> 2 & 1) & ~(c >> 3 & 1)); }
        else if ((c >> 2 & 3) == 3) { t2 = 2; t1 = 2; t0 = c & 3; }
        else { t2 = c >> 4; t1 = c >> 2 & 3; t0 = (c >> 1 & 1) << 1 | ((c & 1) & ~(c >> 1 & 1)); }
        if (t0 == t[0] && t1 == t[1] && t2 == t[2] && t3 == t[3] && t4 == t[4]) return (uint8_t)T;
    }
    return 0;
}
/* a coloured one: a colour, a darker shade of it for the outline, and the alpha, with 16 weights of 3 steps each */
static void astc_rgba_edge(const uint8_t *px, uint8_t *out) {
    int top = 0, best = -1, low = 255 * 3, a0 = 255, a1 = 0;
    for (int i = 0; i < 16; i++) {
        const uint8_t *p = px + i * 4;
        int v = p[0] + p[1] + p[2];
        a0 = p[3] < a0 ? p[3] : a0; a1 = p[3] > a1 ? p[3] : a1;
        if (!p[3]) continue;
        if (v > best) { best = v; top = i; }
        low = v < low ? v : low;
    }
    int scale = best > 0 ? low * 256 / best : 0;
    scale = scale > 255 ? 255 : scale;
    low = best * scale / 256;
    const uint8_t *c = px + top * 4;
    uint64_t head = 0x451 | 10ull << 13 | (uint64_t)c[0] << 17 | (uint64_t)c[1] << 25 | (uint64_t)c[2] << 33 | (uint64_t)scale << 41 | (uint64_t)a0 << 49 | (uint64_t)a1 << 57;
    uint8_t w[35] = {0};
    for (int i = 0; i < 16; i++) {
        const uint8_t *p = px + i * 4;
        int d = best > low ? best - low : 1, e = a1 > a0 ? a1 - a0 : 1, q = ((p[0] + p[1] + p[2] - low) * 4 / d + 1) / 2;
        w[i * 2] = (uint8_t)(q < 0 ? 0 : q > 2 ? 2 : q);
        w[i * 2 + 1] = (uint8_t)(((p[3] - a0) * 4 / e + 1) / 2);
    }
    memset(out, 0, 16);
    memcpy(out, &head, 8);
    out[8] = (uint8_t)(a1 >> 7);
    #define BIT(at) out[(at) >> 3] |= (uint8_t)(1 << ((at) & 7))
    BIT(74); BIT(75);                                        /* the second weight is the alpha's; 52 bits of weights follow */
    for (int g = 0; g < 7; g++) for (int T = trits(w + (ptrdiff_t)g * 5), k = 0; k < (g < 6 ? 8 : 4); k++) if (T >> k & 1) BIT(127 - (g * 8 + k));
    #undef BIT
}
/* the same for a coloured block: RGBA endpoints of 8 bits and 16 weights of 2 bits, or RGB ones and 3 bits where nothing is see-through */
static void astc_rgba(const uint8_t *px, uint8_t *out) {
    int a = 0, b = 0, best = 0, d[4], ch = 3;
    for (int i = 0; i < 16; i++) if (px[i * 4 + 3] != 255) ch = 4;
    for (int i = 0; i < 16; i++) for (int j = i + 1; j < 16; j++) {
        int n = 0;
        for (int c = 0; c < 4; c++) n += (px[i * 4 + c] - px[j * 4 + c]) * (px[i * 4 + c] - px[j * 4 + c]);
        if (n > best) { best = n; a = i; b = j; }
    }
    if (px[a * 4] + px[a * 4 + 1] + px[a * 4 + 2] > px[b * 4] + px[b * 4 + 1] + px[b * 4 + 2]) { int t = a; a = b; b = t; }      /* the larger sum second, or the decoder swaps them */
    memset(out, 0, 16);
    #define BITS(at, n, v) for (int k_ = 0; k_ < (n); k_++) if ((v) >> k_ & 1) out[((at) + k_) >> 3] |= (uint8_t)(1 << (((at) + k_) & 7))
    int wb = ch == 4 ? 2 : 3, top = (1 << wb) - 1;
    BITS(0, 11, ch == 4 ? 0x42 : 0x53); BITS(13, 4, ch == 4 ? 12 : 8);
    for (int c = 0; c < ch; c++) { BITS(17 + c * 16, 8, px[a * 4 + c]); BITS(25 + c * 16, 8, px[b * 4 + c]); d[c] = px[b * 4 + c] - px[a * 4 + c]; }
    for (int i = 0; i < 16; i++) {
        int t = 0;
        for (int c = 0; c < ch; c++) t += (px[i * 4 + c] - px[a * 4 + c]) * d[c];
        int q = best ? (t * 2 * top / best + 1) / 2 : 0;
        q = q < 0 ? 0 : q > top ? top : q;
        for (int k = 0; k < wb; k++) if (q >> k & 1) out[(127 - (i * wb + k)) >> 3] |= (uint8_t)(1 << ((127 - (i * wb + k)) & 7));      /* weights come from the block's end, backwards */
    }
    #undef BITS
}
/* how far the block is from the texels, as they look: a clear texel's colour does not count */
static long astc_error(const uint8_t *px, const uint8_t *blk) {
    uint8_t back[64];
    long sum = 0;
    if (tex_decode_block_rgba8(FMT_ASTC4, blk, back, 16)) return LONG_MAX;
    for (int i = 0; i < 64; i += 4) {
        for (int c = 0; c < 3; c++) { long d = (px[i + c] * px[i + 3] - back[i + c] * back[i + 3]) / 255; sum += d * d; }
        sum += 3L * (px[i + 3] - back[i + 3]) * (px[i + 3] - back[i + 3]);
    }
    return sum;
}
/* the encoding that comes closest */
static void astc_best(const uint8_t *px, uint8_t *out) {
    static void (*const TRY[])(const uint8_t *, uint8_t *) = {astc_rgba, astc_rgba_edge, astc_la, astc_la_edge};
    int n = 4;
    for (int i = 0; n == 4 && i < 16; i++) if (px[i * 4 + 3] && (abs(px[i * 4] - px[i * 4 + 1]) > 8 || abs(px[i * 4 + 1] - px[i * 4 + 2]) > 8)) n = 2;      /* the last two hold no colour */
    long least = LONG_MAX;
    for (int i = 0; i < n; i++) {
        uint8_t blk[16];
        TRY[i](px, blk);
        long e = astc_error(px, blk);
        if (e < least) { least = e; memcpy(out, blk, 16); }
    }
}
/* the encoders against the decoder the renderers use: 0 = it cannot be trusted here, and the pictures stay the game's */
static int astc_ok(void) {
    static int ok = -1;
    if (ok < 0) {
        uint8_t px[64], blk[16], back[64];
        for (int i = 0; i < 16; i++) { px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = (uint8_t)(40 + i * 12); px[i * 4 + 3] = (uint8_t)(255 - i * 9); }
        astc_la(px, blk);
        ok = tex_decode_block_rgba8(FMT_ASTC4, blk, back, 16) == 0;
        for (int i = 0; ok && i < 64; i++) ok = abs(px[i] - back[i]) <= 14;
        for (int i = 0; i < 16; i++) { px[i * 4] = (uint8_t)(20 + i * 3); px[i * 4 + 1] = (uint8_t)(60 + i * 12); px[i * 4 + 2] = (uint8_t)(10 + i); px[i * 4 + 3] = (uint8_t)(255 - i * 4); }
        astc_rgba(px, blk);
        ok = ok && tex_decode_block_rgba8(FMT_ASTC4, blk, back, 16) == 0;
        for (int i = 0; ok && i < 64; i++) ok = abs(px[i] - back[i]) <= 34;      /* 4 weight steps */
        for (int i = 0; i < 16; i++) px[i * 4 + 3] = 255;
        astc_rgba(px, blk);
        ok = ok && tex_decode_block_rgba8(FMT_ASTC4, blk, back, 16) == 0;
        for (int i = 0; ok && i < 64; i++) ok = abs(px[i] - back[i]) <= 18;      /* 8 */
        for (int i = 0; i < 16; i++) { px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = i % 4 < 2 ? 40 : 160; px[i * 4 + 3] = (uint8_t)(i / 4 * 85); }
        astc_la_edge(px, blk);
        ok = ok && tex_decode_block_rgba8(FMT_ASTC4, blk, back, 16) == 0;
        for (int i = 0; ok && i < 64; i++) ok = abs(px[i] - back[i]) <= 4;
        for (int i = 0; i < 16; i++) { int in = i % 4 < 2; px[i * 4] = in ? 200 : 25; px[i * 4 + 1] = in ? 64 : 8; px[i * 4 + 2] = in ? 48 : 6; px[i * 4 + 3] = (uint8_t)(i / 4 % 3 * 127); }
        astc_rgba_edge(px, blk);
        ok = ok && tex_decode_block_rgba8(FMT_ASTC4, blk, back, 16) == 0;
        for (int i = 0; ok && i < 64; i++) ok = abs(px[i] - back[i]) <= 4;
        if (!ok) printf("button prompts: the ASTC self-check failed, the game's button pictures stay\n");
    }
    return ok;
}
/* what stands for glyph g: s = 1 everywhere, 0 where the symbol is; 0 = the game's own letter stays */
static int symbol(uint8_t *s, int g, int family, int by_letter, const uint8_t *rb) {
    static const char *const sw_txt[16] = {"A", "B", "X", "Y", "L3", "R3", "L", "R", "ZL", "ZR", "+", "-", "LFT", "UP", "RGT", "DWN"};
    static const char *const ps_txt[16] = {0, 0, 0, 0, "L3", "R3", "L1", "R1", "L2", "R2", 0, 0, "LFT", "UP", "RGT", "DWN"};
    typedef void Face(uint8_t *);
    int b = -1;
    for (int k = 0; k < 16; k++) if (g_pro_glyph[k] == g) { b = k; break; }
    if (b < 0) return 0;
    int p = rb && family != 4 ? rb_physical_of(rb, b) : b;
    memset(s, 1, S * S);
    if (family == 4) {
        int vk = bound(b);
        char t[4];
        if (vk == 1 || vk == 2 || vk == 4) snprintf(t, sizeof t, "M%d", vk == 4 ? 3 : vk); else key_label(vk, t);
        if (!t[0]) return 0;
        text(s, t);
    } else if (family == 1) {
        int sp = p < 2 && by_letter ? p ^ 1 : p;
        if (sp == b) return 0;
        text(s, sw_txt[sp]);
    } else if (p == RB_PLUS) {
        bars_across(s);
    } else if (p == RB_MINUS) {
        bars_up(s);
    } else if (p < 4) {
        ((Face *[]){by_letter ? ps_cross : ps_circle, by_letter ? ps_circle : ps_cross, by_letter ? ps_square : ps_triangle, by_letter ? ps_triangle : ps_square})[p](s);
    } else {
        text(s, ps_txt[p]);
    }
    return 1;
}
/* the symbol in the letter's box of an image w wide (was: as the game made it): the cap's shade row by row, the letter's
 * darkness for the symbol; the box grows by 2 texels to take the letter's soft edge along */
static void stamp(uint8_t *rgba, const uint8_t *was, int w, int h, const Icon *ic, const uint8_t *s, int *box) {
    int sx0 = S, sx1 = -1, sy0 = S, sy1 = -1;
    for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) if (!s[j * S + i]) { sx0 = i < sx0 ? i : sx0; sx1 = i > sx1 ? i : sx1; sy0 = j < sy0 ? j : sy0; sy1 = j > sy1 ? j : sy1; }
    if (sx1 < 0) return;
    int side = ic->w > ic->h ? ic->w : ic->h;                /* a name of two letters may be wider than the game's one */
    float k = (float)side * SS / (sx1 - sx0 + 1), ky = (float)side * SS / (sy1 - sy0 + 1);      /* texels a unit of the art */
    k = k < ky ? k : ky;
    float cx = ic->x + ic->w / 2.f, cy = ic->y + ic->h / 2.f, mx = (sx0 + sx1 + 1) / (2.f * SS), my = (sy0 + sy1 + 1) / (2.f * SS);
    int gw = (int)(k * (sx1 - sx0 + 1) / SS) + 1, gh = (int)(k * (sy1 - sy0 + 1) / SS) + 1;
    gw = gw > ic->w ? gw : ic->w; gh = gh > ic->h ? gh : ic->h;
    int x0 = (int)(cx - gw / 2.f) - 2, y0 = (int)(cy - gh / 2.f) - 2, x1 = x0 + gw + 5, y1 = y0 + gh + 5;
    x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > w ? w : x1; y1 = y1 > h ? h : y1;
    box[0] = x0 < box[0] ? x0 : box[0]; box[1] = y0 < box[1] ? y0 : box[1]; box[2] = x1 > box[2] ? x1 : box[2]; box[3] = y1 > box[3] ? y1 : box[3];
    long frame = 0, fn = 0;
    int lo = 255, hi = 0;
    #define LUM(p) ((p)[0] > (p)[1] ? ((p)[0] > (p)[2] ? (p)[0] : (p)[2]) : ((p)[1] > (p)[2] ? (p)[1] : (p)[2]))      /* a cap may be coloured */
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        int v = LUM(was + ((size_t)y * w + x) * 4);
        if (x < ic->x || x >= ic->x + ic->w || y < ic->y || y >= ic->y + ic->h) { frame += v; fn++; }
        lo = v < lo ? v : lo; hi = v > hi ? v : hi;
    }
    int light = !fn || frame / fn > 127, inkv = light ? lo : hi;      /* a dark letter on a light cap, or the other way round */
    for (int y = y0; y < y1; y++) {
        int face = light ? 0 : 255;
        const uint8_t *fp = was + ((size_t)y * w + x0) * 4;      /* the texel of that shade: its colour */
        for (int x = x0 > 2 ? x0 - 2 : 0; x < (x1 + 2 < w ? x1 + 2 : w); x++) { const uint8_t *p = was + ((size_t)y * w + x) * 4; int v = LUM(p); if (light ? v > face : v < face) { face = v; fp = p; } }
        for (int x = x0; x < x1; x++) {
            int i0 = (int)floorf(((x - cx) / k + mx) * SS + .5f), i1 = (int)floorf(((x + 1 - cx) / k + mx) * SS + .5f);
            int j0 = (int)floorf(((y - cy) / k + my) * SS + .5f), j1 = (int)floorf(((y + 1 - cy) / k + my) * SS + .5f), n = 0;
            if (i1 <= i0) i1 = i0 + 1;
            if (j1 <= j0) j1 = j0 + 1;
            for (int j = j0; j < j1; j++) for (int i = i0; i < i1; i++) n += i >= 0 && i < S && j >= 0 && j < S && !s[j * S + i];
            int c = n * 255 / ((i1 - i0) * (j1 - j0));
            uint8_t *px = rgba + ((size_t)y * w + x) * 4;
            const uint8_t *o = was + ((size_t)y * w + x) * 4, *bp = abs(LUM(o) - face) * 20 < face ? o : fp;      /* a texel nearly of that shade stays: the face may be shaded */
            if (ic->cut) { px[0] = px[1] = px[2] = 255; px[3] = (uint8_t)(255 - c); }
            else for (int ch = 0; ch < 3; ch++) px[ch] = (uint8_t)(bp[ch] + ((face ? inkv * fp[ch] / face : inkv) - bp[ch]) * c / 255);
        }
    }
    #undef LUM
}
/* where a cap cannot be told from what touches it, or fills its picture: its box, by the letter's x */
typedef struct { uint64_t hash; uint16_t letter_x, x, y, w, h; } Cap;
static const Cap CAPS[] = {
    {0xc757c1e66b8f892bull, 17, 2, 8, 56, 49}, {0xc757c1e66b8f892bull, 80, 70, 8, 56, 49},      /* ZL + ZR: the plus touches both */
    {0xf4e2f4a62bfac064ull, 173, 113, 100, 290, 290},                                            /* the face of the round button model */
    {0xf54b1bbe63dcdf85ull, 0, 0, 0, 72, 72},      /* 16 steps of filling up: over the letter alone, the fill around it stays */
};
/* the box of the cap under a letter: the shape around it that is not see-through; the whole picture's when there is no
 * letter. 0 = none, 2 = what is around the letter stays */
static int cap_box(const uint8_t *was, int w, int h, const Icon *ic, int *b) {
    if (ic->cut == CAP) { b[0] = ic->x; b[1] = ic->y; b[2] = ic->x + ic->w; b[3] = ic->y + ic->h; return 2; }
    for (const Cap *c = CAPS; c < CAPS + sizeof CAPS / sizeof CAPS[0]; c++) if (c->hash == ic->hash && (c->letter_x == ic->x || !c->letter_x)) {
        b[0] = c->letter_x ? c->x : ic->x + ic->w / 2 - c->w / 2; b[1] = c->letter_x ? c->y : ic->y + ic->h / 2 - c->h / 2;
        b[2] = b[0] + c->w; b[3] = b[1] + c->h;
        return c->letter_x ? 1 : 2;
    }
    b[0] = w; b[1] = h; b[2] = b[3] = 0;
    size_t n = (size_t)w * h, top = 0;
    int *stack = malloc(n * sizeof *stack);
    uint8_t *seen = calloc(n, 1);
    if (stack && seen) {
        int x0 = ic->w ? ic->x : 0, y0 = ic->w ? ic->y : 0, x1 = ic->w ? ic->x + ic->w : w, y1 = ic->w ? ic->y + ic->h : h;
        #define PUSH(x, y) do { size_t at = (size_t)(y) * w + (x); if (!seen[at] && was[at * 4 + 3] > 127) { seen[at] = 1; stack[top++] = (int)at; } } while (0)
        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) PUSH(x, y);
        while (top) {
            int at = stack[--top], x = at % w, y = at / w;
            b[0] = x < b[0] ? x : b[0]; b[1] = y < b[1] ? y : b[1]; b[2] = x + 1 > b[2] ? x + 1 : b[2]; b[3] = y + 1 > b[3] ? y + 1 : b[3];
            if (x) PUSH(x - 1, y);
            if (y) PUSH(x, y - 1);
            if (x + 1 < w) PUSH(x + 1, y);
            if (y + 1 < h) PUSH(x, y + 1);
        }
        #undef PUSH
    }
    free(stack); free(seen);
    return b[2] > b[0];
}
/* the coloured picture `art` in place of a cap and its letter */
static void replace_cap(uint8_t *rgba, const uint8_t *was, int w, int h, const Icon *ic, int art, int *box) {
    int c[4], pad = ic->g == PAD || ic->g == PAD_FLAT, found = cap_box(was, w, h, ic, c);
    float iw, ih;
    if (!found) return;
    xbox_art_ink(art, &iw, &ih);
    float cw = (float)(c[2] - c[0]), ch = (float)(c[3] - c[1]), side, cx = (float)(c[0] + c[2]) / 2, cy;
    if (pad) {                                               /* a controller for half of one: as wide, and up to half as high again */
        side = cw / iw;
        side = side < 1.5f * ch / ih ? side : 1.5f * ch / ih;
        side = side < (h - 2) / ih ? side : (h - 2) / ih;
        cy = (float)(c[1] + c[3]) / 2;
        cy = cy < side * ih / 2 + 1 ? side * ih / 2 + 1 : cy > h - 1 - side * ih / 2 ? h - 1 - side * ih / 2 : cy;
    } else {                                                 /* by the cap's width alone: a cap pressed down is lower, not smaller */
        side = cw / (ih > iw ? ih * 1.18f : iw);
        cy = c[1] + (ch < cw * .92f || ic->cut == CAP ? ch : cw * .92f) / 2;
    }
    int keep = found == 2 || was[3] == 255;                  /* a model's texture has no see-through border to clear to */
    for (int y = c[1] > 4 ? c[1] - 4 : 0; !keep && y < c[3] + 4 && y < h; y++) {
        int x0 = c[0] > 4 ? c[0] - 4 : 0, x1 = c[2] + 4 < w ? c[2] + 4 : w;
        for (int x = x0; x < x1; x++) { uint8_t *p = rgba + ((size_t)y * w + x) * 4; p[0] = p[1] = p[2] = ic->g == PAD_FLAT ? 255 : 16; p[3] = 0; }
    }
    xbox_art_draw(rgba, w, h, art, cx, cy, side);
    int x0 = (int)(cx - side * iw / 2) - 2, x1 = (int)(cx + side * iw / 2) + 3, y0 = (int)(cy - side * ih / 2) - 2, y1 = (int)(cy + side * ih / 2) + 3;
    x0 = x0 < c[0] - 4 ? x0 : c[0] - 4; x1 = x1 > c[2] + 4 ? x1 : c[2] + 4; y0 = y0 < c[1] - 4 ? y0 : c[1] - 4; y1 = y1 > c[3] + 4 ? y1 : c[3] + 4;
    x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > w ? w : x1; y1 = y1 > h ? h : y1;
    box[0] = x0 < box[0] ? x0 : box[0]; box[1] = y0 < box[1] ? y0 : box[1]; box[2] = x1 > box[2] ? x1 : box[2]; box[3] = y1 > box[3] ? y1 : box[3];
}
/* every live picture from the game's own blocks, like paint(); all = 0: only the ones that came since the last paint */
static void paint_icons(int family, int by_letter, const uint8_t *rb, int all) {
    uint8_t *s = (family > 1 || rb) && astc_ok() ? malloc(S * S) : NULL;
    for (LiveIcon *l = g_icon; l < g_icon + ICON_MAX; l++) {
        if (!l->mem || (l->done && !all)) continue;
        l->done = 1;
        const TexLayout *L = &l->L;
        int w = L->lvl_w[0], h = L->lvl_h[0], box[4] = {w, h, 0, 0};
        size_t n = (size_t)w * h * 4;
        uint8_t *rgba = s ? malloc(n * 2 + L->lvl_linear_size[0]) : NULL;
        memcpy(l->shown, l->orig, L->layer_size);
        if (rgba) {
            uint8_t *was = rgba + n, *lin = was + n;
            tex_deswizzle_level(L, 0, l->orig, lin);
            tex_decode_rgba8(L->format, lin, w, h, was);
            memcpy(rgba, was, n);
            for (const Icon *ic = l->first; ic < ICONS + ICON_N && ic->hash == l->first->hash; ic++) {
                int art = family == 3 ? xbox_art_of(ic->g, by_letter, rb) : -1;
                if (art >= 0) replace_cap(rgba, was, w, h, ic, art, box);
                else if (family != 3 && ic->w && symbol(s, ic->g, family, by_letter, rb)) stamp(rgba, was, w, h, ic, s, box);
            }
            int x0 = box[0], y0 = box[1], x1 = box[2], y1 = box[3], bw = tex_format(L->format)->bw, bh = tex_format(L->format)->bh;
            for (int lv = 0; x1 > x0 && lv < L->levels; lv++) {      /* the blocks under the letters, at every level; rgba halves in place */
                int lw = L->lvl_w[lv], lh = L->lvl_h[lv], wb = L->lvl_wb[lv], hb = L->lvl_hb[lv];
                if (lv) for (int y = 0; y < lh; y++) for (int x = 0; x < lw; x++) for (int c = 0; c < 4; c++) {
                    int pw = L->lvl_w[lv - 1], ph = L->lvl_h[lv - 1], xa = x * 2, xb = xa + 1 < pw ? xa + 1 : xa, ya = y * 2, yb = ya + 1 < ph ? ya + 1 : ya;
                    rgba[((size_t)y * lw + x) * 4 + c] = (uint8_t)((rgba[((size_t)ya * pw + xa) * 4 + c] + rgba[((size_t)ya * pw + xb) * 4 + c] + rgba[((size_t)yb * pw + xa) * 4 + c] + rgba[((size_t)yb * pw + xb) * 4 + c] + 2) / 4);
                }
                tex_deswizzle_level(L, lv, l->orig + L->lvl_offset[lv], lin);
                int bx0 = (x0 >> lv) / bw, by0 = (y0 >> lv) / bh, bx1 = ((x1 - 1) >> lv) / bw + 1, by1 = ((y1 - 1) >> lv) / bh + 1;
                for (int by = by0; by < by1 && by < hb; by++) for (int bx = bx0; bx < bx1 && bx < wb; bx++) {
                    uint8_t px[64];
                    /* shortcut: a 4x4 grid of weights whatever the block, so an 8x5 block keeps half its detail across; a 6x5 grid when a letter looks soft */
                    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
                        int tx = bx * bw + (x * (bw - 1) + 1) / 3, ty = by * bh + (y * (bh - 1) + 1) / 3;
                        if (tx >= lw) tx = lw - 1;
                        if (ty >= lh) ty = lh - 1;
                        memcpy(px + (y * 4 + x) * 4, rgba + ((size_t)ty * lw + tx) * 4, 4);
                    }
                    astc_best(px, lin + ((size_t)by * wb + bx) * 16);
                }
                tex_swizzle_level(L, lv, lin, l->shown + L->lvl_offset[lv]);
            }
            free(rgba);
        }
        memcpy(l->mem, l->shown, L->layer_size);
        nvn_gl_memory_written((uint64_t)(uintptr_t)l->mem, L->layer_size);
    }
    free(s);
}

/* GameplayState is on top of the game's state stack (as presence.c asks): no menu, so the gameplay rebinding applies.
 * The pad poll's thread reads it as it is; a state change seen a poll late does no harm. */
int prompts_in_play(void) {
    uint64_t *gsm = *(uint64_t **)(uintptr_t)(GUEST_BASE + 0x1cea920), *play = *(uint64_t **)(uintptr_t)(GUEST_BASE + 0x1c69280);
    uint32_t n = gsm ? *(uint32_t *)gsm : 0;
    return n && gsm[1] && ((uint64_t **)(uintptr_t)gsm[1])[n - 1] == play;
}
/* A change of family repaints every page and picture: 0.6 s with the keyboard's on a fast PC, which froze the game
 * whenever player 1 went from pad to mouse or back (issue 38). So it runs beside the game, the lock held.
 * shortcut: a texture the game makes or frees during those 0.6 s waits for the lock; paint texture by texture, the
 * lock dropped in between, if a device change during a loading screen is seen to stall it. */
typedef struct { int family, by_letter, has_rb; uint8_t rb[16]; uint64_t sig; } Want;
static Want g_want;
static volatile LONG g_busy;
static void repaint(void) {                                    /* lock held */
    const uint8_t *rb = g_want.has_rb ? g_want.rb : NULL;
    paint(g_want.family, g_want.by_letter, rb);
    paint_icons(g_want.family, g_want.by_letter, rb, 1);
    g_family = g_want.family; g_sig = g_want.sig; g_dirty = g_dirty_pages = 0;
    printf("button prompts: %s%s%s\n", g_family == 2 ? "PlayStation" : g_family == 3 ? "Xbox" : g_family == 4 ? "keyboard" : "Switch", g_want.by_letter ? ", face buttons by printed letter" : "", g_want.has_rb ? ", custom controls" : "");
}
static DWORD WINAPI repaint_thread(void *p) {
    (void)p;
    AcquireSRWLockExclusive(&g_lock);
    repaint();
    ReleaseSRWLockExclusive(&g_lock);
    g_busy = 0;
    return 0;
}
/* From player 1's pad poll: repaint when the device in use, the bindings or the settings change, or a page came. */
__declspec(dllimport) extern volatile int game_xbox_pad;      /* game_shim_eh.c */
void prompts_tick(void) {
    int in_play = prompts_in_play();
    int family = nnpad_button_prompts(), by_letter = family > 1 && family < 4 && nnpad_prompts_by_letter(), any = 0;
    game_xbox_pad = family == 3;
    uint8_t rb[16];
    int has_rb = family != 4 && in_play && nnpad_bind_live() && nnpad_bind_get(rb) && rb_valid(rb) && !rb_is_default(rb);
    uint64_t sig = (uint64_t)(by_letter + has_rb * 4) + 1;
    if (has_rb) for (int i = 0; i < 16; i++) sig = sig * 31 + rb[i];
    if (family == 4) { for (int i = 0; i < KB_N; i++) sig = sig * 31 + (uint64_t)nnpad_kb_vk(i); sig = sig * 2 + (uint64_t)nnpad_mouse_cfg(NULL, NULL); }
    if (g_busy) return;                                        /* the repaint has the lock; the next poll looks again */
    AcquireSRWLockExclusive(&g_lock);
    for (Live *l = g_live; l < g_live + LIVE_MAX; l++) {
        if (l->mem && memcmp(l->mem, l->shown, bytes_of(l->p))) { free(l->orig); *l = (Live){0}; }      /* not what we left there: the game has reused the memory */
        any |= l->mem != NULL;
    }
    for (LiveIcon *l = g_icon; l < g_icon + ICON_MAX; l++) {
        if (l->mem && memcmp(l->mem, l->shown, l->L.layer_size)) { free(l->orig); *l = (LiveIcon){0}; }
        any |= l->mem != NULL;
    }
    if (any && (family != g_family || sig != g_sig)) {         /* another family: everything again, on a thread of its own */
        g_want.family = family; g_want.by_letter = by_letter; g_want.has_rb = has_rb; g_want.sig = sig;
        if (has_rb) memcpy(g_want.rb, rb, 16);
        HANDLE h = CreateThread(NULL, 0, repaint_thread, NULL, 0, NULL);
        if (h) { g_busy = 1; CloseHandle(h); } else repaint();
    } else if (any && g_dirty) {                               /* new textures, at once: they are right when first drawn */
        if (g_dirty_pages) paint(family, by_letter, has_rb ? rb : NULL);
        paint_icons(family, by_letter, has_rb ? rb : NULL, 0);
        g_dirty = g_dirty_pages = 0;
    }
    ReleaseSRWLockExclusive(&g_lock);
}

/* a picture of ICONS? */
static void icon_texture(uint8_t *mem, const uint8_t *limit, const TexLayout *L) {
    if (L->width > 512 || L->height > 512 || L->layers != 1 || L->linear || L->levels > TEX_MAX_LEVELS || (limit && mem + L->layer_size > limit)) return;
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < L->lvl_size[0]; i++) h = (h ^ mem[i]) * 0x100000001b3ull;
    for (const Icon *ic = ICONS; ic < ICONS + ICON_N; ic++) if (ic->hash == h && ic->x + ic->w <= L->width && ic->y + ic->h <= L->height) {
        AcquireSRWLockExclusive(&g_lock);
        LiveIcon *l = g_icon;
        while (l < g_icon + ICON_MAX && l->mem) l++;
        uint8_t *copy = l < g_icon + ICON_MAX ? malloc(L->layer_size * 2) : NULL;
        if (copy) {
            *l = (LiveIcon){.first = ic, .mem = mem, .orig = copy, .shown = copy + L->layer_size, .L = *L};
            memcpy(l->orig, mem, L->layer_size); memcpy(l->shown, mem, L->layer_size);
            g_dirty = 1;
        }
        ReleaseSRWLockExclusive(&g_lock);
        prompts_tick();
        return;
    }
}
/* TEST ONLY (HL_PROMPTDUMP=<folder>): every compressed texture up to 1024 texels as <hash>_<w>x<h>_<format>.png, the hash
 * as ICONS has it, to find the button pictures that are not in the table */
static void dump_texture(const uint8_t *mem, const uint8_t *limit, const TexLayout *L) {
    static const char *dir;
    static int asked;
    if (!asked) { dir = getenv("HL_PROMPTDUMP"); asked = 1; }
    const TexFormat *f = dir && mem ? tex_format(L->format) : NULL;
    if (!f || f->bw < 4 || L->width > 1024 || L->height > 1024 || L->layers != 1 || L->linear || (limit && mem + L->layer_size > limit)) return;
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < L->lvl_size[0]; i++) h = (h ^ mem[i]) * 0x100000001b3ull;
    char path[1024];
    snprintf(path, sizeof path, "%s/%016llx_%dx%d_%02x.png", dir, (unsigned long long)h, L->width, L->height, L->format);
    size_t n = (size_t)L->lvl_w[0] * L->lvl_h[0] * 4;
    uint8_t *rgba = GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES ? malloc(n + L->lvl_linear_size[0]) : NULL;
    if (!rgba) return;
    tex_deswizzle_level(L, 0, mem, rgba + n);
    if (tex_decode_rgba8(L->format, rgba + n, L->lvl_w[0], L->lvl_h[0], rgba) == 0) tex_write_png(path, rgba, L->lvl_w[0], L->lvl_h[0]);
    free(rgba);
}
/* nvn_gl.c tex_initialize: is this a font page with prompts, or a picture of a button? */
void prompts_texture(uint8_t *mem, const uint8_t *limit, const TexLayout *L) {
    int format = L->format, width = L->width, height = L->height;
    dump_texture(mem, limit, L);
    if ((format == FMT_ASTC4 || format == FMT_ASTC66 || format == FMT_ASTC85) && mem) { icon_texture(mem, limit, L); return; }
    if (format != FMT_BC3 || width != height || (width != 512 && width != 1024) || !mem) return;
    size_t n = (size_t)width * width;
    if (limit && mem + n > limit) return;
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++) h = (h ^ mem[i]) * 0x100000001b3ull;
    for (const Page *p = PAGES; p < PAGES + sizeof PAGES / sizeof PAGES[0]; p++) if (p->hash == h && p->size == width) {
        AcquireSRWLockExclusive(&g_lock);
        Live *l = g_live;
        while (l < g_live + LIVE_MAX && l->mem) l++;
        uint8_t *copy = l < g_live + LIVE_MAX ? malloc(n * 2) : NULL;
        if (copy) {
            *l = (Live){.p = p, .mem = mem, .orig = copy, .shown = copy + n};
            memcpy(l->orig, mem, n); memcpy(l->shown, mem, n);
            cells_of(l);
            g_dirty = g_dirty_pages = 1;
        }
        ReleaseSRWLockExclusive(&g_lock);
        prompts_tick();
        return;
    }
}
/* nvn_gl.c tex_finalize */
void prompts_texture_gone(const uint8_t *mem) {
    AcquireSRWLockExclusive(&g_lock);
    for (Live *l = g_live; l < g_live + LIVE_MAX; l++) if (l->mem == mem) { free(l->orig); *l = (Live){0}; }
    for (LiveIcon *l = g_icon; l < g_icon + ICON_MAX; l++) if (l->mem == mem) { free(l->orig); *l = (LiveIcon){0}; }
    ReleaseSRWLockExclusive(&g_lock);
}

/* ---------------------------------------------------------------- the same buttons for a screen the port draws (guide.c) */
static void stick(uint8_t *s, char side, int press) {
    disc(s, 20, 20, 13, 1); disc(s, 20, 20, press ? 11.8f : 11.2f, 0); disc(s, 20, 20, press ? 10.8f : 9.4f, 1);
    if (side) text(s, (char[]){side, 0});
}
static int button_shape(uint8_t *s, int g, int family, int by_letter, const uint8_t *rb) {      /* s = 1 where it is; 0 = no such button */
    int b = -1;
    for (int k = 0; k < 16; k++) if (g_pro_glyph[k] == g) b = k;
    memset(s, 0, S * S);
    if (family == 4) {
        if (g == G_DPAD) keys(s, 12);
        else if (g == G_STICK || g == G_STICK_L) keys(s, 16);
        else if (g == G_STICK_R && nnpad_mouse_cfg(NULL, NULL)) mouse(s, 0);
        else if (g == G_STICK_R) keys(s, 20);
        else if (b >= 0) key(s, b);
        else return 0;
        return 1;
    }
    if (g == G_STICK || g == G_STICK_L || g == G_STICK_R) { stick(s, g == G_STICK_L ? 'L' : g == G_STICK_R ? 'R' : 0, 0); return 1; }
    if (g == G_DPAD) { box(s, 16, 9, 24, 31, 2, 1); box(s, 9, 16, 31, 24, 2, 1); return 1; }
    if (b < 0) return 0;
    int p = rb ? rb_physical_of(rb, b) : b;
    if (p < 2 && by_letter && family == 1) p ^= 1;
    if (p == RB_STICK_L || p == RB_STICK_R) { stick(s, p == RB_STICK_L ? 'L' : 'R', 1); return 1; }
    if (family == 2) {
        if (p < 4) ((void (*[])(uint8_t *)){by_letter ? ps_cross : ps_circle, by_letter ? ps_circle : ps_cross, by_letter ? ps_square : ps_triangle, by_letter ? ps_triangle : ps_square})[p](s);
        else if (p == RB_PLUS) bars_across(s);
        else if (p == RB_MINUS) bars_up(s);
        else if (p == RB_L || p == RB_R) bumper(s, p == RB_L ? "L1" : "R1");
        else if (p == RB_ZL || p == RB_ZR) trigger(s, p == RB_ZL ? "L2" : "R2");
    } else if (p == RB_L || p == RB_R) bumper(s, p == RB_L ? "L" : "R");
    else if (p == RB_ZL || p == RB_ZR) trigger(s, p == RB_ZL ? "ZL" : "ZR");
    else if (p < 4 || p == RB_PLUS || p == RB_MINUS) letter_disc(s, (char[]){"ABXY      +-"[p], 0});
    if (p >= RB_LEFT) {
        box(s, 16, 9, 24, 31, 2, 1); box(s, 9, 16, 31, 24, 2, 1);
        float x = p == RB_LEFT ? 12.5f : p == RB_RIGHT ? 27.5f : 20, y = p == RB_UP ? 12.5f : p == RB_DOWN ? 27.5f : 20;
        disc(s, x, y, 2.4f, 0);
    }
    return 1;
}
/* the button of the console font's character `code` as the prompts show it now, side x side RGBA; 0 = none */
int prompts_picture(unsigned code, int side, uint8_t *rgba) {
    int g = 0, family = nnpad_button_prompts(), by_letter = family > 1 && family < 4 && nnpad_prompts_by_letter();
    while (g < NSEQ && SEQ[g] != code) g++;
    if (g == NSEQ || side < 1) return 0;
    g = g == G_PLUS2 ? G_PLUS : g == G_MINUS2 ? G_MINUS : g;
    uint8_t rb[16];
    int has_rb = family != 4 && nnpad_bind_live() && nnpad_bind_get(rb) && rb_valid(rb) && !rb_is_default(rb);
    if (family == 3) {
        int art = xbox_art_of(g, by_letter, has_rb ? rb : NULL);
        float w, h;
        if (art < 0) return 0;
        xbox_art_ink(art, &w, &h);
        xbox_art_draw(rgba, side, side, art, side / 2.f, side / 2.f, side * 0.94f / (w > h ? w : h));
        return 1;
    }
    uint8_t *s = malloc(S * S);
    int ok = s && button_shape(s, g, family, by_letter, has_rb ? rb : NULL);
    const float part = 27, from = (CELL - part) / 2;           /* the middle of the cell, where the shapes are */
    for (int y = 0; ok && y < side; y++) for (int x = 0; x < side; x++) {
        int x0 = (int)((from + x * part / side) * SS), x1 = (int)((from + (x + 1) * part / side) * SS), y0 = (int)((from + y * part / side) * SS), y1 = (int)((from + (y + 1) * part / side) * SS), in = 0;
        if (x1 <= x0) x1 = x0 + 1;
        if (y1 <= y0) y1 = y0 + 1;
        for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) in += s[j * S + i];
        uint8_t *p = rgba + ((size_t)y * side + x) * 4;
        p[0] = p[1] = p[2] = 255; p[3] = (uint8_t)(in * 255 / ((x1 - x0) * (y1 - y0)));
    }
    free(s);
    return ok;
}
