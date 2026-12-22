/* The Guide's pages (webdoc.h): parse, cascade, layout, paint. Only what those pages use of HTML and CSS is here; anything
 * else in them is passed over. A page is a tree of WebNodes. A class change marks it `stale`: the next call cascades and
 * lays out again and the whole page is painted. Between changes only the boxes that move (animations, videos) are. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"
#define SIMPLEWEBP_IMPLEMENTATION
#define SIMPLEWEBP_DISABLE_STDIO
#include "third_party/simplewebp.h"
#include "webdoc.h"

#define PAGE_W 1280.0f
#define PAGE_H 720.0f
enum { D_NONE, D_BLOCK, D_INLINE, D_IBLOCK, D_FLEX };
enum { P_STATIC, P_REL, P_ABS, P_FIXED };
enum { AL_START, AL_CENTER, AL_END, AL_STRETCH };
enum { OP_MOVE, OP_SCALE, OP_TURN, OP_N };
enum { MAX_STOPS = 6, MAX_CLIPS = 24, MAX_POINTS = 24, MAX_DIRTY = 24, SUB = 4, PARTS = 6, SHARED = 60000 };      /* PARTS threads fill a shape of SHARED pixels and more */

typedef struct { float px, pct; int set; } Len;              /* set 0: auto */
typedef struct { float r, g, b, a; } Col;
typedef struct { float deg; int n; Col c[MAX_STOPS]; float at[MAX_STOPS]; } Grad;      /* n 0: none */
typedef struct { float v[OP_N][2]; int order[OP_N], n; } Xform;
typedef struct { float x, y, blur; Col c; } Shadow;
typedef struct { int fill_forwards, linear, name; float dur, delay, count; } Anim;      /* name 0: none; count < 0: for ever */
typedef struct {
    int display, pos, justify, align, talign, font, hidden, clip_n, shadows, z, has_z, img_bg;
    Len w, h, minw, maxw, minh, off[4];                      /* off, margin, pad: top right bottom left */
    float margin[4], pad[4], border, fs, lh, opacity, fade, bright, bgx, bgy, radius;      /* lh < 0: the font's own; fade: seconds a new opacity takes */
    Col col, bg, border_col;
    Grad grad;
    Shadow shadow[3];
    Xform xf;
    Len clip[4][2];
    Anim anim;
} Style;

typedef struct Img { struct Img *next; char *path; uint8_t *file; size_t size; int w, h, frames, at; size_t *frame; float each, dense; uint8_t *px, *strip; } Img;      /* px: BGRA, the colours already times the alpha */      /* at: the frame px holds; strip: every frame, of a picture that is not a file */
typedef struct { int name; uint8_t *data; stbtt_fontinfo f; float asc, desc, gap; int ok; char *path; } Font;
typedef struct Bits { struct Bits *next; uint64_t key; int w, h, x, y; uint8_t *a; uint8_t *rgba; } Bits;      /* a line of text as coverage; x, y: from the pen's place to its corner */

typedef struct Run { struct Run *next; WebNode *style; char *text; unsigned glyph; float x, y, fs; } Run;      /* y: the baseline */
typedef struct { int name; char *value; } Attr;
struct WebNode {
    WebNode *up, *first, *last, *next, *flow;                /* flow: the page's order */
    int tag, id, cls[12], ncls, nth, is_last;
    Attr attr[10]; int nattr;
    char *text;
    Style s;
    float x, y, w, h, sx, sy;                                /* the border box, in the page; sx, sy: where the flow would have it (absolute) */
    Run *runs;
    double anim_at, fade_at, shown_at; float fade_from;
    float bb[4]; uint64_t look; int drawn;                    /* the last picture: its box on the screen and what it looked like */
};
typedef struct { int tag, id, cls[3], ncls, nth, child; char lang[8]; } Comp;      /* nth: 1 odd, 2 even, 3 last; child: '>' before it */
typedef struct { Comp c[5]; int n, weight, order; const char *decl; } Rule;
typedef struct { float at; const char *decl; } Key;
typedef struct { int name; Key k[12]; int n; } Frames;
typedef struct Block { struct Block *next; size_t used, cap; } Block;
typedef struct { float x[MAX_POINTS], y[MAX_POINTS]; int n; } Poly;
typedef struct { float a, b, c, d, e, f; } Mat;               /* x' = a x + c y + e, y' = b x + d y + f */

struct Web {
    WebGlyph *glyph; WebPicture *picture; WebShare *share;
    char **name; int names, name_cap;                        /* tags, ids, classes, attributes as numbers from 1 */
    Img *imgs; Font font[16], plain; int fonts; Bits *bits; int nbits;
    Block *page, *lines;                                     /* memory of the page and of its last layout */
    char dir[600], css[600], lang[16];                      /* the page's folder, its style sheets' */
    Rule *rule; int rules, rule_cap;
    Frames *frames; int nframes, frame_cap;
    WebNode *root, *body, *tail;
    int stale, whole, pw, ph;
    float scroll, now_scroll, doc_h;
    double now;
    uint8_t *out; float scale;                               /* while it paints */
    Poly clip[MAX_CLIPS]; int clips, box[4];                 /* box: only these pixels */
    float *cov;
};

/* ---------------------------------------------------------------- memory, names, files */
static void *take(Block **b, size_t n) {
    n = (n + 15) & ~(size_t)15;
    if (!*b || (*b)->used + n > (*b)->cap) {
        size_t cap = n > 65536 ? n : 65536;
        Block *k = calloc(1, sizeof *k + 16 + cap);
        k->next = *b; k->cap = cap; *b = k;
    }
    void *p = (uint8_t *)(*b) + sizeof(Block) + (*b)->used;
    (*b)->used += n;
    return p;
}
static void drop(Block **b) { while (*b) { Block *k = *b; *b = k->next; free(k); } }
static char *copy(Block **b, const char *s, size_t n) { char *p = take(b, n + 1); memcpy(p, s, n); p[n] = 0; return p; }
static int name_of(Web *w, const char *s, size_t n) {
    for (int i = 0; i < w->names; i++) if (!strncmp(w->name[i], s, n) && !w->name[i][n]) return i + 1;
    if (w->names == w->name_cap) w->name = realloc(w->name, (size_t)(w->name_cap = w->name_cap * 2 + 256) * sizeof *w->name);
    char *p = malloc(n + 1);
    memcpy(p, s, n); p[n] = 0;
    w->name[w->names++] = p;
    return w->names;
}
#define NAME(w, s) name_of(w, s, strlen(s))
static uint8_t *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *p = n > 0 ? malloc((size_t)n + 1) : NULL;
    if (p && fread(p, 1, (size_t)n, f) != (size_t)n) { free(p); p = NULL; }
    fclose(f);
    if (p) { p[n] = 0; *size = (size_t)n; }
    return p;
}
/* `ref` as a file beside `dir`, its ../ taken away: the same picture has one name on every page */
static void path_of(const char *dir, const char *ref, char *out, size_t cap) {
    char d[600];
    snprintf(d, sizeof d, "%s", dir);
    for (;;) {
        if (!strncmp(ref, "../", 3)) { char *c = strrchr(d, '/'); if (c) *c = 0; ref += 3; }
        else if (!strncmp(ref, "./", 2)) ref += 2;
        else break;
    }
    snprintf(out, cap, "%s/%s", d, ref);
}

/* ---------------------------------------------------------------- inflate (RFC 1950, 1951): WOFF's tables */
typedef struct { const uint8_t *p, *end; uint32_t bits; int n; } In;
static int bit(In *in) {
    if (!in->n) { in->bits = in->p < in->end ? *in->p++ : 0; in->n = 8; }
    int b = in->bits & 1;
    in->bits >>= 1; in->n--;
    return b;
}
static int bits(In *in, int n) { int v = 0; for (int i = 0; i < n; i++) v |= bit(in) << i; return v; }
typedef struct { uint16_t count[16], sym[288]; } Huff;
static void huff(Huff *h, const uint8_t *len, int n) {
    uint16_t at[16] = {0};
    memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    for (int i = 1; i < 16; i++) at[i] = (uint16_t)(at[i - 1] + h->count[i - 1]);
    for (int i = 0; i < n; i++) if (len[i]) h->sym[at[len[i]]++] = (uint16_t)i;
}
static int symbol(In *in, const Huff *h) {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; l++) {
        code |= bit(in);
        int c = h->count[l];
        if (code - c < first) return h->sym[index + code - first];
        index += c; first = (first + c) << 1; code <<= 1;
    }
    return -1;
}
static int inflate_to(const uint8_t *src, size_t n, uint8_t *out, size_t cap) {
    static const uint16_t base[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258}, dbase[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t extra[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0}, dextra[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13}, order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    if (n < 6) return 0;
    In in = {src + 2, src + n, 0, 0};
    size_t o = 0;
    for (int last = 0; !last;) {
        last = bit(&in);
        int type = bits(&in, 2);
        if (type == 0) {
            in.n = 0;
            if (in.end - in.p < 4) return 0;
            size_t len = in.p[0] | (size_t)in.p[1] << 8;
            in.p += 4;
            if (len > (size_t)(in.end - in.p) || len > cap - o) return 0;
            memcpy(out + o, in.p, len);
            in.p += len; o += len;
            continue;
        }
        if (type == 3) return 0;
        uint8_t len[320] = {0};
        Huff lit, dist;
        if (type == 1) {
            memset(len, 8, 144); memset(len + 144, 9, 112); memset(len + 256, 7, 24); memset(len + 280, 8, 8);
            huff(&lit, len, 288);
            memset(len, 5, 30);
            huff(&dist, len, 30);
        } else {
            int nl = bits(&in, 5) + 257, nd = bits(&in, 5) + 1, nc = bits(&in, 4) + 4;
            if (nl > 286 || nd > 30) return 0;
            for (int i = 0; i < nc; i++) len[order[i]] = (uint8_t)bits(&in, 3);
            huff(&lit, len, 19);
            for (int i = 0; i < nl + nd;) {
                int s = symbol(&in, &lit);
                if (s < 0) return 0;
                if (s < 16) { len[i++] = (uint8_t)s; continue; }
                if (s == 16 && !i) return 0;
                uint8_t v = s == 16 ? len[i - 1] : 0;
                int r = s == 16 ? 3 + bits(&in, 2) : s == 17 ? 3 + bits(&in, 3) : 11 + bits(&in, 7);
                if (i + r > nl + nd) return 0;
                while (r--) len[i++] = v;
            }
            Huff l2;
            huff(&l2, len, nl);
            huff(&dist, len + nl, nd);
            lit = l2;
        }
        for (;;) {
            int s = symbol(&in, &lit);
            if (s < 0 || in.p > in.end) return 0;
            if (s < 256) { if (o >= cap) return 0; out[o++] = (uint8_t)s; continue; }
            if (s == 256) break;
            s -= 257;
            if (s >= 29) return 0;
            size_t l = base[s] + (size_t)bits(&in, extra[s]);
            int d = symbol(&in, &dist);
            if (d < 0 || d >= 30) return 0;
            size_t back = dbase[d] + (size_t)bits(&in, dextra[d]);
            if (back > o || l > cap - o) return 0;
            while (l--) { out[o] = out[o - back]; o++; }
        }
    }
    return o == cap;
}

/* ---------------------------------------------------------------- fonts */
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static uint8_t *woff_to_sfnt(const uint8_t *d, size_t n) {
    if (n < 44 || be32(d) != 0x774f4646) return NULL;
    int tables = d[12] << 8 | d[13];
    size_t size = be32(d + 16), at = 12 + 16 * (size_t)tables;
    if (44 + 20 * (size_t)tables > n || size < at || size > 64u << 20) return NULL;
    uint8_t *o = calloc(1, size + 16);
    memcpy(o, d + 4, 4);
    o[4] = d[12]; o[5] = d[13];
    for (int i = 0; i < tables; i++) {
        const uint8_t *e = d + 44 + 20 * i;
        size_t off = be32(e + 4), comp = be32(e + 8), orig = be32(e + 12);
        if (off > n || comp > n - off || orig > size - at || comp > orig) { free(o); return NULL; }
        uint8_t *t = o + 12 + 16 * i;
        memcpy(t, e, 4);
        put32(t + 4, be32(e + 16)); put32(t + 8, (uint32_t)at); put32(t + 12, (uint32_t)orig);
        if (comp == orig) memcpy(o + at, d + off, orig);
        else if (!inflate_to(d + off, comp, o + at, orig)) { free(o); return NULL; }
        at = (at + orig + 3) & ~(size_t)3;
        if (at > size) at = size;
    }
    return o;
}
static void font_measure(Font *f) {
    int a, d, g;
    float k = stbtt_ScaleForMappingEmToPixels(&f->f, 1);
    stbtt_GetFontVMetrics(&f->f, &a, &d, &g);
    f->asc = a * k; f->desc = -d * k; f->gap = g * k;
}
void web_font(Web *w, const unsigned char *sfnt) { if ((w->plain.ok = stbtt_InitFont(&w->plain.f, sfnt, 0)) != 0) font_measure(&w->plain); }
static Font *font_ready(Web *w, int i) {
    if (i < 1 || i > w->fonts) return w->plain.ok ? &w->plain : NULL;
    Font *f = &w->font[i - 1];
    if (!f->data) {
        size_t n = 0;
        uint8_t *raw = read_file(f->path, &n);
        f->data = raw ? woff_to_sfnt(raw, n) : NULL;
        free(raw);
        f->ok = f->data && stbtt_InitFont(&f->f, f->data, 0);
        if (f->ok) font_measure(f);
        else { printf("guide: the font %s cannot be read\n", f->path); if (!f->data) f->data = calloc(1, 1); }
    }
    return f->ok ? f : w->plain.ok ? &w->plain : NULL;
}
static int utf8(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    int c = *p++, more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (more) c &= 0x3f >> more;
    while (more-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 63);
    *s = (const char *)p;
    return c;
}
static float width_of(const Font *f, const char *s, float fs) {
    float k = stbtt_ScaleForMappingEmToPixels(&f->f, fs);
    int x = 0, before = 0, adv, lsb;
    while (*s) {
        int g = stbtt_FindGlyphIndex(&f->f, utf8(&s));
        if (before) x += stbtt_GetGlyphKernAdvance(&f->f, before, g);
        stbtt_GetGlyphHMetrics(&f->f, g, &adv, &lsb);
        x += adv; before = g;
    }
    return x * k;
}

/* ---------------------------------------------------------------- pictures */
static uint32_t le(const uint8_t *p, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v |= (uint32_t)p[i] << (8 * i); return v; }
static int decode(const uint8_t *file, size_t size, int w, int h, uint8_t *px) {
    simplewebp *p = NULL;
    size_t pw = 0, ph = 0;
    if (simplewebp_load_from_memory((void *)file, size, NULL, &p) != SIMPLEWEBP_NO_ERROR) return 0;
    simplewebp_get_dimensions(p, &pw, &ph);
    int ok = pw == (size_t)w && ph == (size_t)h && simplewebp_decode(p, px, NULL) == SIMPLEWEBP_NO_ERROR;
    simplewebp_unload(p);
    return ok;
}
static void ready(Img *m) {                                  /* a decoder's RGBA to px's form */
    for (size_t i = 0; i < (size_t)m->w * m->h * 4; i += 4) {
        uint8_t *p = m->px + i;
        unsigned a = p[3], r = p[0];
        p[0] = (uint8_t)((p[2] * a + 127) / 255); p[1] = (uint8_t)((p[1] * a + 127) / 255); p[2] = (uint8_t)((r * a + 127) / 255);
    }
}
/* frame i's pixels in img->px. A frame of an animation is the chunks of a picture: they get a file's head of their own. */
static void frame_show(Img *m, int i) {
    if (m->at == i || !m->px || !m->frames) return;
    m->at = i;
    if (m->strip) { memcpy(m->px, m->strip + (size_t)i * m->w * m->h * 4, (size_t)m->w * m->h * 4); ready(m); return; }
    const uint8_t *c = m->file + m->frame[i];
    size_t n = le(c + 4, 4) - 16;
    uint8_t *f = calloc(1, n + 30);
    int alpha = !memcmp(c + 24, "ALPH", 4);
    size_t head = alpha ? 30 : 12;
    memcpy(f, "RIFF", 4); memcpy(f + 8, "WEBP", 4);
    uint32_t total = (uint32_t)(head - 8 + n);
    for (int k = 0; k < 4; k++) f[4 + k] = (uint8_t)(total >> (8 * k));
    if (alpha) { memcpy(f + 12, "VP8X", 4); f[16] = 10; f[20] = 0x10; for (int k = 0; k < 3; k++) { f[24 + k] = (uint8_t)((m->w - 1) >> (8 * k)); f[27 + k] = (uint8_t)((m->h - 1) >> (8 * k)); } }
    memcpy(f + head, c + 24, n);
    if (!decode(f, head + n, m->w, m->h, m->px)) memset(m->px, 0, (size_t)m->w * m->h * 4);
    ready(m);
    free(f);
}
/* the one SVG of the pages, the arrow of a page that goes on below: a red disc with an arrow cut out, on 80 x 80 */
static void scroll_arrow(Img *m) {
    m->w = m->h = 160;
    m->px = calloc(1, (size_t)m->w * m->h * 4);
    for (int y = 0; y < m->h; y++) for (int x = 0; x < m->w; x++) {
        int in = 0;
        for (int k = 0; k < 16; k++) {
            float px = (x + (k % 4 + .5f) / 4) / 2, py = (y + (k / 4 + .5f) / 4) / 2, dx = fabsf(px - 40.3f);
            int arrow = (dx < 9.2f && py > 20.2f && py < 41) || (py >= 41 && py < 64.7f && dx < 64.7f - py);
            in += (px - 40) * (px - 40) + (py - 40) * (py - 40) < 36.8f * 36.8f && !arrow;
        }
        uint8_t *p = m->px + ((size_t)y * m->w + x) * 4;
        p[0] = 0xd3; p[1] = 0x14; p[2] = 0x19; p[3] = (uint8_t)(in * 255 / 16);
    }
    ready(m);
}
static Img *image(Web *w, const char *ref, int css) {      /* css: named in a style sheet, so beside that */
    char path[1200];
    if (!ref || !*ref) return NULL;
    path_of(css ? w->css : w->dir, ref, path, sizeof path);
    for (Img *m = w->imgs; m; m = m->next) if (!strcmp(m->path, path)) return m->w ? m : NULL;
    Img *m = calloc(1, sizeof *m);
    m->next = w->imgs; w->imgs = m; m->at = -1; m->dense = 1;
    m->path = strdup(path);
    char name[80];
    const char *base = strrchr(path, '/') + 1;
    WebArt art = {0};
    snprintf(name, sizeof name, "%.*s", (int)strcspn(base, "."), base);
    if (w->picture && (m->strip = w->picture(name, &art))) {
        m->w = art.w; m->h = art.h; m->frames = art.frames; m->each = art.each; m->dense = art.dense;
        m->px = calloc(1, (size_t)m->w * m->h * 4);
        frame_show(m, 0);
        return m;
    }
    if (strstr(path, ".svg")) { scroll_arrow(m); return m; }
    m->file = read_file(path, &m->size);
    const uint8_t *d = m->file;
    if (d && m->size > 30 && !memcmp(d + 12, "VP8X", 4) && (d[20] & 2)) {
        m->w = (int)le(d + 24, 3) + 1; m->h = (int)le(d + 27, 3) + 1;
        for (int pass = 0; pass < 2; pass++) {
            m->frames = 0;
            for (size_t i = 12; i + 8 <= m->size;) {
                size_t n = le(d + i + 4, 4);
                if (n > m->size - i - 8) break;
                if (!memcmp(d + i, "ANMF", 4) && n > 24 && (int)le(d + i + 14, 3) + 1 == m->w && (int)le(d + i + 17, 3) + 1 == m->h) {      /* every frame of these files is a whole picture */
                    if (pass) { m->frame[m->frames] = i; m->each = le(d + i + 20, 3) / 1000.0f; }
                    m->frames++;
                }
                i += 8 + n + (n & 1);
            }
            if (!pass) m->frame = calloc((size_t)m->frames + 1, sizeof *m->frame);
        }
        if (m->each <= 0) m->each = 0.1f;
        m->px = calloc(1, (size_t)m->w * m->h * 4);
        frame_show(m, 0);
    } else if (d) {
        simplewebp *p = NULL;
        if (simplewebp_load_from_memory(m->file, m->size, NULL, &p) == SIMPLEWEBP_NO_ERROR) {
            size_t pw = 0, ph = 0;
            simplewebp_get_dimensions(p, &pw, &ph);
            m->px = calloc(1, pw * ph * 4);
            if (simplewebp_decode(p, m->px, NULL) == SIMPLEWEBP_NO_ERROR) { m->w = (int)pw; m->h = (int)ph; ready(m); }
            simplewebp_unload(p);
        }
        free(m->file); m->file = NULL;
    }
    if (!m->w) { printf("guide: the picture %s cannot be read\n", path); return NULL; }
    return m;
}

/* ---------------------------------------------------------------- HTML */
static void put_utf8(char *o, size_t *n, unsigned c) {
    if (c < 0x80) o[(*n)++] = (char)c;
    else if (c < 0x800) { o[(*n)++] = (char)(0xc0 | c >> 6); o[(*n)++] = (char)(0x80 | (c & 63)); }
    else { o[(*n)++] = (char)(0xe0 | (c >> 12 & 15)); o[(*n)++] = (char)(0x80 | (c >> 6 & 63)); o[(*n)++] = (char)(0x80 | (c & 63)); }
}
static char *text_of(Block **b, const char *s, size_t n) {   /* entities read, white space as one space */
    static const struct { const char *name; unsigned c; } E[] = {{"amp;", '&'}, {"lt;", '<'}, {"gt;", '>'}, {"quot;", '"'}, {"nbsp;", 0xa0}, {"apos;", '\''}};
    char *o = take(b, n + 1);
    size_t k = 0;
    for (size_t i = 0; i < n;) {
        if (s[i] == '&') {
            unsigned c = 0;
            size_t used = 0;
            for (size_t e = 0; e < sizeof E / sizeof E[0]; e++) if (!strncmp(s + i + 1, E[e].name, strlen(E[e].name))) { c = E[e].c; used = strlen(E[e].name) + 1; }
            if (!c && s[i + 1] == '#') { char *end; c = (unsigned)(s[i + 2] == 'x' ? strtoul(s + i + 3, &end, 16) : strtoul(s + i + 2, &end, 10)); used = (size_t)(end - (s + i)) + (*end == ';'); }
            if (c) { put_utf8(o, &k, c); i += used; continue; }
        }
        if (strchr(" \t\r\n", s[i])) { if (!k || o[k - 1] != ' ') o[k++] = ' '; i++; continue; }
        o[k++] = s[i++];
    }
    o[k] = 0;
    return o;
}
static WebNode *node_new(Web *w, WebNode *up, int tag) {
    WebNode *n = take(&w->page, sizeof *n);
    n->up = up; n->tag = tag; n->fade_at = -1;
    if (up) { if (up->last) up->last->next = n; else up->first = n; up->last = n; }
    if (w->tail) w->tail->flow = n;
    w->tail = n;
    return n;
}
static void classes_of(Web *w, WebNode *n, const char *v) {
    n->ncls = 0;
    while (*v) {
        size_t l = strcspn(v, " \t\r\n");
        if (l && n->ncls < 12) n->cls[n->ncls++] = name_of(w, v, l);
        v += l; v += strspn(v, " \t\r\n");
    }
}
static void html(Web *w, const char *s) {
    WebNode *at = w->root = node_new(w, NULL, NAME(w, "html"));
    const char *l = strstr(s, "lang=\"");
    if (l) snprintf(w->lang, sizeof w->lang, "%.*s", (int)strcspn(l + 6, "\""), l + 6);
    s = strstr(s, "<body");
    while (s && *s) {
        if (*s != '<') {
            size_t n = strcspn(s, "<");
            char *t = text_of(&w->page, s, n);
            if (t[0]) node_new(w, at, 0)->text = t;
            s += n;
            continue;
        }
        if (!strncmp(s, "<!--", 4)) { s = strstr(s, "-->"); if (s) s += 3; continue; }
        if (s[1] == '/') { if (at->up) at = at->up; s = strchr(s, '>'); if (s) s++; continue; }
        size_t tl = strcspn(s + 1, " \t\r\n/>");
        int tag = name_of(w, s + 1, tl);
        WebNode *n = node_new(w, at, tag);
        s += 1 + tl;
        int closed = 0;
        while (*s && *s != '>') {
            s += strspn(s, " \t\r\n");
            if (*s == '/') { closed = 1; s++; continue; }
            size_t nl = strcspn(s, "= \t\r\n/>");
            if (!nl) break;
            const char *an = s;
            s += nl;
            const char *v = "";
            if (*s == '=' && s[1] == '"') { size_t vl = strcspn(s + 2, "\""); v = text_of(&w->page, s + 2, vl); s += 3 + vl; }
            if (n->nattr < 10) { n->attr[n->nattr].name = name_of(w, an, nl); n->attr[n->nattr++].value = (char *)v; }
            if (!strncmp(an, "id=", 3)) n->id = NAME(w, v);
            if (!strncmp(an, "class=", 6)) classes_of(w, n, v);
        }
        if (*s) s++;
        const char *tn = w->name[tag - 1];
        if (!strcmp(tn, "body")) w->body = n;
        if (!strcmp(tn, "script")) { s = strstr(s, "</script>"); if (s) s += 9; continue; }
        if (!closed && strcmp(tn, "img") && strcmp(tn, "br")) at = n;
    }
    for (WebNode *n = w->root; n; n = n->flow) {             /* places among the siblings */
        int k = 0;
        WebNode *last = NULL;
        for (WebNode *c = n->first; c; c = c->next) if (c->tag) { c->nth = ++k; last = c; }
        if (last) last->is_last = 1;
    }
}

/* ---------------------------------------------------------------- CSS: the sheets */
static const char *skip_space(const char *s) { return s + strspn(s, " \t\r\n"); }
static void selector(Web *w, const char *s, size_t n, const char *decl) {
    Rule r = {0};
    const char *end = s + n;
    int child = 0;
    while (s < end) {
        s = skip_space(s);
        if (s >= end) break;
        if (*s == '>') { child = 1; s++; continue; }
        if (r.n == 5) return;
        Comp *c = &r.c[r.n++];
        c->child = child; child = 0;
        while (s < end && !strchr(" \t\r\n>", *s)) {
            char kind = strchr(".#:", *s) ? *s++ : 0;
            size_t l = strcspn(s, ".#:( \t\r\n>,{");
            if (!l) return;
            if (kind == '.') { if (c->ncls == 3) return; c->cls[c->ncls++] = name_of(w, s, l); r.weight += 100; }
            else if (kind == '#') { c->id = name_of(w, s, l); r.weight += 10000; }
            else if (!kind) { if (*s != '*') { c->tag = name_of(w, s, l); r.weight++; } }
            else {
                r.weight += 100;
                if (!strncmp(s, "nth-child(odd", 13)) c->nth = 1;
                else if (!strncmp(s, "nth-child(even", 14)) c->nth = 2;
                else if (!strncmp(s, "last-child", 10)) c->nth = 3;
                else if (!strncmp(s, "lang(", 5)) snprintf(c->lang, sizeof c->lang, "%.*s", (int)strcspn(s + 5, ")"), s + 5);
                else return;
                if (s[l] == '(') l += strcspn(s + l, ")") + 1;
            }
            s += l;
        }
    }
    if (!r.n) return;
    r.decl = decl;
    if (w->rules == w->rule_cap) w->rule = realloc(w->rule, (size_t)(w->rule_cap = w->rule_cap * 2 + 256) * sizeof *w->rule);
    r.order = w->rules;
    w->rule[w->rules++] = r;
}
static int value_of(const char *decl, const char *prop, char *out, size_t cap) {      /* the last one wins, as in a rule */
    size_t pl = strlen(prop);
    int found = 0;
    for (const char *s = decl; *(s = skip_space(s));) {
        size_t n = strcspn(s, ";"), k = strcspn(s, ":");
        if (k < n && k == pl && !strncmp(s, prop, pl)) {
            const char *v = skip_space(s + k + 1);
            size_t l = n - (size_t)(v - s);
            while (l && strchr(" \t\r\n", v[l - 1])) l--;
            snprintf(out, cap, "%.*s", (int)l, v);
            found = 1;
        }
        s += n + (s[n] == ';');
    }
    return found;
}
static void font_face(Web *w, const char *decl) {
    char v[300], path[1200];
    if (!value_of(decl, "font-family", v, sizeof v)) return;
    int name = name_of(w, v + 1, strcspn(v + 1, "\"'"));
    for (int i = 0; i < w->fonts; i++) if (w->font[i].name == name) return;
    if (w->fonts == 16 || !value_of(decl, "src", v, sizeof v)) return;
    char *a = strchr(v, '('), *b = a ? strpbrk(a + 2, "\"')") : NULL;
    if (!b) return;
    *b = 0;
    path_of(w->css, a + 2, path, sizeof path);
    Font *f = &w->font[w->fonts++];
    f->name = name;
    f->path = strdup(path);
}
static float frac(const char *s) { return !strncmp(s, "from", 4) ? 0 : !strncmp(s, "to", 2) ? 1 : (float)atof(s) / 100; }
static void rules(Web *w, const char *text) {
    char *keep = copy(&w->page, text, strlen(text)), *s = keep;
    for (char *c; (c = strstr(keep, "/*"));) { char *e = strstr(c + 2, "*/"); size_t l = e ? (size_t)(e + 2 - c) : strlen(c); memset(c, ' ', l); }
    while (*(s = (char *)skip_space(s))) {
        size_t l = strcspn(s, "{;");
        if (s[l] != '{') { s += l + (s[l] == ';'); continue; }
        char *body = s + l + 1;
        if (!strncmp(s, "@keyframes", 10)) {
            if (w->nframes == w->frame_cap) w->frames = realloc(w->frames, (size_t)(w->frame_cap = w->frame_cap * 2 + 32) * sizeof *w->frames);
            Frames *f = &w->frames[w->nframes++];
            memset(f, 0, sizeof *f);
            const char *nm = skip_space(s + 10);
            f->name = name_of(w, nm, strcspn(nm, " \t\r\n{"));
            for (s = body; *(s = (char *)skip_space(s)) && *s != '}';) {
                char *o = strchr(s, '{'), *e = o ? strchr(o, '}') : NULL;
                if (!e) break;
                *e = 0;
                if (f->n < 12) { f->k[f->n].at = frac(s); f->k[f->n++].decl = o + 1; }
                s = e + 1;
            }
            if (*s) s++;
            continue;
        }
        char *e = strchr(body, '}');
        if (!e) break;
        *e = 0;
        if (*s == '@') { if (!strncmp(s, "@font-face", 10)) font_face(w, body); }
        else for (char *p = s; p < s + l;) { size_t k = strcspn(p, ",{"); selector(w, p, k, body); p += k + 1; }
        s = e + 1;
    }
}
static void sheet(Web *w, const char *file) {
    size_t n;
    char *t = (char *)read_file(file, &n);
    if (!t) { printf("guide: the style sheet %s cannot be read\n", file); return; }
    snprintf(w->css, sizeof w->css, "%.*s", (int)(strrchr(file, '/') - file), file);
    rules(w, t);
    free(t);
}
static int is(const WebNode *n, int cls) { for (int i = 0; i < n->ncls; i++) if (n->cls[i] == cls) return 1; return 0; }
static int same_word(const char *a, const char *b, size_t n) { for (size_t i = 0; i < n; i++) if ((a[i] | 32) != (b[i] | 32)) return 0; return 1; }
static int fits(const Web *w, const Comp *c, const WebNode *n) {
    if (!n->tag || (c->tag && c->tag != n->tag) || (c->id && c->id != n->id)) return 0;
    for (int i = 0; i < c->ncls; i++) if (!is(n, c->cls[i])) return 0;
    if (c->nth && (c->nth == 3 ? !n->is_last : (n->nth & 1) != (c->nth == 1))) return 0;
    return !c->lang[0] || same_word(w->lang, c->lang, strlen(c->lang));
}
static int matches(const Web *w, const Rule *r, const WebNode *n) {
    int i = r->n - 1;
    if (!fits(w, &r->c[i], n)) return 0;
    for (; i > 0; i--) {
        int child = r->c[i].child;
        for (n = n->up; n && !fits(w, &r->c[i - 1], n); n = child ? NULL : n->up) {}
        if (!n) return 0;
    }
    return 1;
}

/* ---------------------------------------------------------------- CSS: the values */
static Len len_of(const char *s, const char **end, float em) {
    Len l = {0, 0, 1};
    s = skip_space(s);
    if (!strncmp(s, "calc(", 5)) {                            /* a percentage and a length: calc(100% - 4px) */
        s += 5;
        float sign = 1;
        while (*s && *s != ')') {
            s = skip_space(s);
            if (*s == '-' && s[1] == ' ') { sign = -1; s++; continue; }
            if (*s == '+' && s[1] == ' ') { sign = 1; s++; continue; }
            const char *e = s;
            Len p = len_of(s, &e, em);
            if (e == s) break;
            l.px += sign * p.px; l.pct += sign * p.pct;
            s = e;
        }
        if (*s) s++;
    } else if (!strncmp(s, "auto", 4) || !strncmp(s, "none", 4)) { l.set = 0; s += 4; }
    else {
        char *e;
        float v = strtof(s, &e);
        if (e == s) { l.set = 0; if (end) *end = s; return l; }
        s = e;
        if (*s == '%') { l.pct = v / 100; s++; }
        else if (!strncmp(s, "px", 2)) { l.px = v; s += 2; }
        else if (!strncmp(s, "em", 2)) { l.px = v * em; s += 2; }
        else l.px = v;
    }
    if (end) *end = s;
    return l;
}
static float px_of(Len l, float of) { return l.px + l.pct * of; }
static Col col_of(const char *s, const char **end) {
    Col c = {0, 0, 0, 0};
    s = skip_space(s);
    if (*s == '#') {
        char h[7] = "";
        size_t n = strspn(s + 1, "0123456789abcdefABCDEF");
        for (int i = 0; i < 6; i++) h[i] = n >= 6 ? s[1 + i] : s[1 + i / 2];
        unsigned long v = strtoul(h, NULL, 16);
        c = (Col){(float)(v >> 16), (float)(v >> 8 & 255), (float)(v & 255), 1};
        s += 1 + n;
    } else if (!strncmp(s, "rgb", 3)) {
        const char *p = strchr(s, '(') + 1;
        float v[4] = {0, 0, 0, 1};
        for (int i = 0; i < 4 && *p != ')'; i++) { char *e; v[i] = strtof(p, &e); p = e + strspn(e, ", "); }
        c = (Col){v[0], v[1], v[2], v[3]};
        s = p + (*p == ')');
    } else s += strcspn(s, " ,;)");
    if (end) *end = s;
    return c;
}
static void sides(const char *v, float *o, float em, float of) {      /* one to four values; auto counts as nothing */
    float a[4];
    int n = 0;
    while (n < 4 && *(v = skip_space(v))) { const char *e = v; Len l = len_of(v, &e, em); if (e == v) break; a[n++] = px_of(l, of); v = e; }
    if (!n) return;
    o[0] = a[0]; o[1] = n > 1 ? a[1] : a[0]; o[2] = n > 2 ? a[2] : a[0]; o[3] = n > 3 ? a[3] : o[1];
}
static Grad grad_of(const char *v) {
    Grad g = {0};
    const char *p = strstr(v, "linear-gradient(");
    if (!p) return g;
    char *e;
    g.deg = strtof(p + 16, &e);
    p = strchr(e, ',');
    while (p && *p == ',' && g.n < MAX_STOPS) {
        g.c[g.n] = col_of(p + 1, &p);
        g.at[g.n] = strtof(p, &e) / 100;
        p = e + strspn(e, "% ");
        g.n++;
    }
    return g;
}
static Xform xform_of(const char *v) {
    Xform x = {{{0, 0}, {1, 1}, {0, 0}}, {0}, 0};
    while (*(v = skip_space(v)) && x.n < OP_N) {
        const char *a = strchr(v, '(');
        if (!a) break;
        int op = v[0] == 't' ? OP_MOVE : v[0] == 's' ? OP_SCALE : OP_TURN;
        char *e;
        float p = strtof(a + 1, &e), q = *(e += strspn(e, "pxdeg ")) == ',' ? strtof(e + 1, NULL) : op == OP_SCALE ? p : 0;
        x.v[op][0] = p; x.v[op][1] = q;
        x.order[x.n++] = op;
        v = strchr(a, ')');
        if (!v) break;
        v++;
    }
    return x;
}
static int align_of(const char *v) { return !strcmp(v, "center") ? AL_CENTER : strstr(v, "end") || !strcmp(v, "right") ? AL_END : !strcmp(v, "stretch") ? AL_STRETCH : AL_START; }
static int font_named(Web *w, const char *v) {
    int name = name_of(w, v + (*v == '"'), strcspn(v + (*v == '"'), "\"'"));
    for (int i = 0; i < w->fonts; i++) if (w->font[i].name == name) return i + 1;
    return !strcmp(w->name[name - 1], "DFYUAN5A") ? font_named(w, "\"DFP_GB_Y5\"") : 0;      /* the Chinese sheet names a font it does not bring */
}
static void apply(Web *w, Style *s, const char *decl) {
    char v[700];
    for (const char *d = decl; *(d = skip_space(d));) {
        size_t n = strcspn(d, ";"), k = strcspn(d, ":");
        if (k < n) {
            const char *t = skip_space(d + k + 1);
            size_t l = n - (size_t)(t - d);
            while (l && strchr(" \t\r\n", t[l - 1])) l--;
            if (l >= sizeof v) l = sizeof v - 1;
            memcpy(v, t, l); v[l] = 0;
            #define P(name) (k == sizeof name - 1 && !strncmp(d, name, k))
            static const char *const SIDE[4] = {"-top", "-right", "-bottom", "-left"};
            float em = s->fs;
            if (P("display")) s->display = !strcmp(v, "none") ? D_NONE : !strcmp(v, "flex") ? D_FLEX : !strcmp(v, "inline") ? D_INLINE : !strcmp(v, "inline-block") ? D_IBLOCK : D_BLOCK;
            else if (P("position")) s->pos = v[0] == 'a' ? P_ABS : v[0] == 'f' ? P_FIXED : v[0] == 'r' ? P_REL : P_STATIC;
            else if (P("visibility")) s->hidden = !strcmp(v, "hidden");
            else if (P("top")) s->off[0] = len_of(v, NULL, em);
            else if (P("right")) s->off[1] = len_of(v, NULL, em);
            else if (P("bottom")) s->off[2] = len_of(v, NULL, em);
            else if (P("left")) s->off[3] = len_of(v, NULL, em);
            else if (P("width")) s->w = len_of(v, NULL, em);
            else if (P("height")) s->h = len_of(v, NULL, em);
            else if (P("min-width")) s->minw = len_of(v, NULL, em);
            else if (P("max-width")) s->maxw = len_of(v, NULL, em);
            else if (P("min-height")) s->minh = len_of(v, NULL, em);
            else if (P("margin")) sides(v, s->margin, em, 0);
            else if (P("padding")) sides(v, s->pad, em, 0);
            else if (k > 7 && !strncmp(d, "margin-", 7)) { for (int i = 0; i < 4; i++) if (k == 6 + strlen(SIDE[i]) && !strncmp(d + 6, SIDE[i], k - 6)) s->margin[i] = len_of(v, NULL, em).px; }
            else if (k > 8 && !strncmp(d, "padding-", 8)) { for (int i = 0; i < 4; i++) if (k == 7 + strlen(SIDE[i]) && !strncmp(d + 7, SIDE[i], k - 7)) s->pad[i] = len_of(v, NULL, em).px; }
            else if (P("border")) { const char *e; s->border = len_of(v, &e, em).px; e = strchr(v, '#'); if (e) s->border_col = col_of(e, NULL); }
            else if (P("border-radius")) s->radius = len_of(v, NULL, em).pct;
            else if (P("background-color")) s->bg = col_of(v, NULL);
            else if (P("background-position")) { const char *p = strstr(v, "top"), *q = strstr(v, "left"); s->bgy = p ? (float)atof(p + 3) : 0; s->bgx = q ? (float)atof(q + 4) : 0; }
            else if (P("background-image")) {
                s->grad = grad_of(v); s->img_bg = 0;
                if (!strncmp(v, "url(", 4)) s->img_bg = name_of(w, v + 5, strcspn(v + 5, "\"')"));
            }
            else if (P("color")) s->col = col_of(v, NULL);
            else if (P("font-family")) s->font = font_named(w, v);
            else if (P("line-height")) s->lh = !strcmp(v, "normal") ? -1 : (float)atof(v);
            else if (P("text-align")) s->talign = align_of(v);
            else if (P("justify-content")) s->justify = align_of(v);
            else if (P("align-items")) s->align = align_of(v);
            else if (P("opacity")) s->opacity = (float)atof(v);
            else if (P("transform")) s->xf = xform_of(v);
            else if (P("filter")) { const char *p = strstr(v, "brightness("); if (p) s->bright = (float)atof(p + 11) / 100; }
            else if (P("z-index")) { s->z = atoi(v); s->has_z = 1; }
            else if (P("transition")) { const char *p = strstr(v, "opacity "); s->fade = p ? (float)atof(p + 8) : 0; }
            else if (P("text-shadow")) {
                s->shadows = 0;
                for (const char *p = v; *p && strcmp(v, "none") && s->shadows < 3;) {
                    Shadow *h = &s->shadow[s->shadows++];
                    h->x = len_of(p, &p, em).px; h->y = len_of(p, &p, em).px; h->blur = len_of(p, &p, em).px;
                    h->c = col_of(p, &p);
                    p += strspn(p, ", ");
                }
            }
            else if (P("-webkit-clip-path")) {
                s->clip_n = 0;
                const char *p = strchr(v, '(');
                while (p && s->clip_n < 4 && *(p = skip_space(p + 1))) { s->clip[s->clip_n][0] = len_of(p, &p, em); s->clip[s->clip_n++][1] = len_of(p, &p, em); p = strchr(p, ','); }
            }
            else if (P("animation")) {
                memset(&s->anim, 0, sizeof s->anim);
                s->anim.count = 1;
                int times = 0;
                for (const char *p = v; *(p = skip_space(p));) {
                    size_t q = strcspn(p, " ");
                    char u[80];
                    snprintf(u, sizeof u, "%.*s", (int)q, p);
                    char *e;
                    float f = strtof(u, &e);
                    if (e != u && (*e == 's' || !strncmp(e, "ms", 2))) { if (*e == 'm') f /= 1000; if (times++) s->anim.delay = f; else s->anim.dur = f; }
                    else if (e != u) s->anim.count = f;
                    else if (!strcmp(u, "infinite")) s->anim.count = -1;
                    else if (!strcmp(u, "linear")) s->anim.linear = 1;
                    else if (!strcmp(u, "forwards")) s->anim.fill_forwards = 1;
                    else if (strcmp(u, "ease") && strcmp(u, "normal") && strcmp(u, "none") && !s->anim.name) s->anim.name = NAME(w, u);
                    p += q;
                }
            }
            #undef P
        }
        d += n + (d[n] == ';');
    }
}
static int cmp_rule(const void *a, const void *b) { const Rule *p = *(Rule *const *)a, *q = *(Rule *const *)b; return p->weight != q->weight ? p->weight - q->weight : p->order - q->order; }
static void cascade(Web *w) {
    int img = NAME(w, "img"), t_span = NAME(w, "span"), br = NAME(w, "br"), al = NAME(w, "al"), a = NAME(w, "a"), b = NAME(w, "b"), ruby = NAME(w, "ruby"), rb = NAME(w, "rb"), rt = NAME(w, "rt"), h1 = NAME(w, "h1");
    for (WebNode *n = w->root; n; n = n->flow) {
        Style s = {0};
        float was_op = n->drawn ? n->s.opacity : -1;
        int was_anim = n->s.anim.name;
        s.opacity = 1; s.bright = 1; s.xf = xform_of(""); s.align = AL_STRETCH; s.lh = -1; s.fs = 16;
        s.display = n->tag == t_span || n->tag == br || n->tag == al || n->tag == a || n->tag == b || n->tag == ruby || n->tag == rb || n->tag == rt || !n->tag ? D_INLINE : n->tag == img ? D_IBLOCK : D_BLOCK;
        if (n->up) { const Style *u = &n->up->s; s.col = u->col; s.fs = u->fs; s.font = u->font; s.lh = u->lh; s.talign = u->talign; s.hidden = u->hidden; s.shadows = u->shadows; memcpy(s.shadow, u->shadow, sizeof s.shadow); }
        if (n->tag == h1) s.fs *= 2;
        const Rule *hit[64];
        int hits = 0;
        if (n->tag) for (int i = 0; i < w->rules && hits < 64; i++) if (matches(w, &w->rule[i], n)) hit[hits++] = &w->rule[i];
        qsort(hit, (size_t)hits, sizeof hit[0], cmp_rule);
        char v[80];
        float up = s.fs;
        for (int i = 0; i < hits; i++) if (value_of(hit[i]->decl, "font-size", v, sizeof v)) s.fs = len_of(v, NULL, up).px;
        const char *own = web_attr(w, n, "style");
        for (int i = 0; i < hits; i++) apply(w, &s, hit[i]->decl);
        if (own) apply(w, &s, own);
        if (n->up && n->up->s.display == D_FLEX && n->tag && s.display == D_INLINE) s.display = D_BLOCK;
        n->s = s;
        n->x = n->y = n->w = n->h = 0;
        if (s.anim.name != was_anim) n->anim_at = w->now;
        if (s.fade > 0 && was_op >= 0 && was_op != s.opacity) { n->fade_from = was_op; n->fade_at = w->now; }
    }
    for (WebNode *n = w->root; n; n = n->flow) if (n->tag && n->s.display == D_BLOCK && n->s.pos < P_ABS) for (WebNode *u = n->up; u && u->s.display == D_INLINE; u = u->up) u->s.display = D_BLOCK;      /* a link around blocks */
}

/* ---------------------------------------------------------------- layout */
enum { FILL, MEASURE };                                      /* MEASURE: as narrow as what is inside, at most what there is */
static void lay(Web *w, WebNode *n, float avail, int mode);
static float edge_x(const WebNode *n) { return n->s.pad[1] + n->s.pad[3] + 2 * n->s.border; }
static float edge_y(const WebNode *n) { return n->s.pad[0] + n->s.pad[2] + 2 * n->s.border; }
static int blank(const WebNode *n) { return !n->tag && (!n->text[0] || !strcmp(n->text, " ")); }
static int gone(const WebNode *n) { return n->tag && n->s.display == D_NONE; }
static int away(const WebNode *n) { return n->tag && n->s.pos >= P_ABS; }

/* a piece of a line: a word, a button's glyph, a picture or box, a word with its reading above it, a forced break */
typedef struct { WebNode *style, *box; char *text, *over; WebNode *over_style; unsigned glyph; float w, over_w; int space, may_break, br; } Piece;
typedef struct { Piece *p; int n, cap, space, ended; } Pieces;      /* ended: the last character forbids a break after it */
static Piece *piece(Web *w, Pieces *l) {
    if (l->n == l->cap) { int cap = l->cap * 2 + 32; Piece *p = take(&w->lines, (size_t)cap * sizeof *p); if (l->n) memcpy(p, l->p, (size_t)l->n * sizeof *p); l->p = p; l->cap = cap; }
    Piece *p = &l->p[l->n++];
    memset(p, 0, sizeof *p);
    p->space = l->space; p->may_break = l->space; l->space = 0;
    return p;
}
static int wide(int c) { return c >= 0x2e80 && !(c >= 0xe000 && c < 0xf900); }
static int no_start(int c) {                                 /* closing marks and small kana do not begin a line */
    static const uint16_t M[] = {'!', ')', ',', '.', ':', ';', '?', '%', 0x201d, 0x2026, 0x3001, 0x3002, 0x3005, 0x300d, 0x300f, 0x3011, 0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063, 0x3083, 0x3085, 0x3087,
        0x30a1, 0x30a3, 0x30a5, 0x30a7, 0x30a9, 0x30c3, 0x30e3, 0x30e5, 0x30e7, 0x30fb, 0x30fc, 0xff01, 0xff05, 0xff09, 0xff0c, 0xff0e, 0xff1a, 0xff1b, 0xff1f};
    for (size_t i = 0; i < sizeof M / sizeof M[0]; i++) if (M[i] == c) return 1;
    return 0;
}
static int no_end(int c) { return c == '(' || c == 0x300c || c == 0x300e || c == 0x3010 || c == 0xff08 || c == 0x201c; }
static float run_width(Web *w, const WebNode *st, const char *t) { Font *f = font_ready(w, st->s.font); return f ? width_of(f, t, st->s.fs) : 0; }
static void words(Web *w, Pieces *l, WebNode *st, const char *t) {
    while (*t) {
        if (*t == ' ') { l->space = 1; t++; continue; }
        const char *s = t, *e = t;
        int c = utf8(&e), first = c, last = c;
        if (c >= 0xe000 && c < 0xf000) {
            Piece *p = piece(w, l);
            p->style = st; p->glyph = (unsigned)c; p->w = st->s.fs;
            p->may_break |= p != l->p;
            l->ended = 0; t = e;
            continue;
        }
        if (!wide(c)) for (const char *q = e; *q && *q != ' '; e = q, last = c) { c = utf8(&q); if (wide(c) || (c >= 0xe000 && c < 0xf000)) break; }
        int joined = l->ended, before = l->n > 0 && !l->p[l->n - 1].br;
        Piece *p = piece(w, l);
        p->style = st; p->text = copy(&w->lines, s, (size_t)(e - s)); p->w = run_width(w, st, p->text);
        if (!p->space && before) { const Piece *q = p - 1; const char *z = q->text; int pc = 0; while (z && *z) pc = utf8(&z); p->may_break = (wide(first) || wide(pc) || q->box || q->over || q->glyph) && !no_start(first) && !joined; }
        l->ended = no_end(last);
        t = e;
    }
}
static void gather(Web *w, Pieces *l, WebNode *n, float avail) {
    if (!n->tag) { words(w, l, n->up, n->text); return; }
    if (gone(n)) return;
    const char *tag = w->name[n->tag - 1];
    if (!strcmp(tag, "br")) { Piece *p = piece(w, l); p->br = 1; p->style = n; l->space = 0; l->ended = 0; return; }
    if (!strcmp(tag, "ruby")) {
        Piece *p = NULL;
        for (WebNode *c = n->first; c; c = c->next) {
            const char *t = c->tag ? w->name[c->tag - 1] : "", *x = c->tag ? (c->first ? c->first->text : NULL) : c->text;
            if (!x || blank(c)) continue;
            if (!strcmp(t, "rt") && p) { p->over = (char *)x; p->over_style = c; p->over_w = run_width(w, c, x); if (p->over_w > p->w) p->w = p->over_w; p = NULL; }
            else {
                const char *z = x;
                int first = utf8(&z), joined = l->ended, at = l->n;
                p = piece(w, l);
                p->style = c->tag ? c : n; p->text = (char *)x; p->w = run_width(w, p->style, x);
                p->may_break |= at > 0 && !no_start(first) && !joined;
                l->ended = 0;
            }
        }
        return;
    }
    if (n->s.display == D_IBLOCK) {
        lay(w, n, avail, MEASURE);
        if (strcmp(tag, "img")) lay(w, n, n->s.w.set ? avail : n->w + n->s.margin[1] + n->s.margin[3], FILL);
        Piece *p = piece(w, l);
        p->style = n->up; p->box = n; p->w = n->w + n->s.margin[1] + n->s.margin[3];
        p->may_break |= p != l->p; l->ended = 0;
        return;
    }
    for (WebNode *c = n->first; c; c = c->next) if (!away(c)) gather(w, l, c, avail);
}
static void metrics(Web *w, const Style *s, float *up, float *down) {      /* a line's part above and below the baseline */
    Font *f = font_ready(w, s->font);
    float a = f ? f->asc * s->fs : s->fs * 0.8f, d = f ? f->desc * s->fs : s->fs * 0.2f, lh = s->lh < 0 ? a + d + (f ? f->gap * s->fs : 0) : s->lh * s->fs;
    *up = a + (lh - a - d) / 2; *down = lh - *up;
}
static void run_add(Web *w, WebNode *n, WebNode *st, char *text, unsigned glyph, float x, float y) {
    Run *r = take(&w->lines, sizeof *r);
    r->style = st; r->text = text; r->glyph = glyph; r->x = x; r->y = y; r->fs = st->s.fs;
    r->next = n->runs; n->runs = r;
}
/* the inline nodes from `c` up to `end` as lines from y on, cw wide; returns the widest line. n holds the runs. */
static float lines(Web *w, WebNode *n, WebNode *c, WebNode *end, float x0, float *y, float cw, int mode) {
    Pieces l = {0};
    float used = 0;
    if (!n->tag) gather(w, &l, n, cw);
    else for (; c != end; c = c->next) if (!away(c)) gather(w, &l, c, cw);
    const Style *own = n->tag ? &n->s : &n->up->s;
    for (int i = 0; i < l.n;) {
        float lw = 0, up, down;
        int k = i, fit = i;
        for (float x = 0; k < l.n; k++) {
            const Piece *p = &l.p[k];
            if (p->br) { fit = k; lw = x; break; }
            if (k > i && p->may_break) { fit = k; lw = x; }
            x += p->w + (p->space && k > i ? run_width(w, p->style, " ") : 0);
            if (x > cw + 0.05f && fit > i) break;
            if (k == l.n - 1) { fit = l.n; lw = x; }
        }
        metrics(w, own, &up, &down);
        for (int j = i; j < fit; j++) {
            const Piece *p = &l.p[j];
            float a, d;
            metrics(w, &p->style->s, &a, &d);
            if (p->box) { float h = p->box->h + p->box->s.margin[0] + p->box->s.margin[2]; a = h > a ? h : a; }
            if (a > up) up = a;
            if (d > down) down = d;
        }
        if (mode == FILL) {
            float x = x0 + (own->talign == AL_CENTER ? (cw - lw) / 2 : own->talign == AL_END ? cw - lw : 0), base = *y + up;
            for (int j = i; j < fit; j++) {
                Piece *p = &l.p[j];
                if (p->space && j > i) x += run_width(w, p->style, " ");
                if (p->box) { p->box->x = x + p->box->s.margin[3]; p->box->y = base - p->box->h - p->box->s.margin[2]; }
                else if (p->glyph) run_add(w, n, p->style, NULL, p->glyph, x, base);
                else if (p->over) {
                    run_add(w, n, p->style, p->text, 0, x + (p->w - run_width(w, p->style, p->text)) / 2, base);
                    Font *f = font_ready(w, p->style->s.font);
                    run_add(w, n, p->over_style, p->over, 0, x + (p->w - p->over_w) / 2, base - (f ? f->asc : 0.8f) * p->style->s.fs * 0.92f);
                } else {
                    int to = j;                               /* the words of one style in a row are one run */
                    size_t len = strlen(p->text);
                    while (to + 1 < fit && !l.p[to + 1].box && !l.p[to + 1].glyph && !l.p[to + 1].over && l.p[to + 1].style == p->style) len += strlen(l.p[++to].text) + 1;
                    char *t = take(&w->lines, len + 1);
                    float rw = p->w;
                    strcpy(t, p->text);
                    for (int q = j + 1; q <= to; q++) { if (l.p[q].space) { strcat(t, " "); rw += run_width(w, p->style, " "); } strcat(t, l.p[q].text); rw += l.p[q].w; }
                    run_add(w, n, p->style, t, 0, x, base);
                    x += rw; j = to;
                    continue;
                }
                x += p->w;
            }
        }
        if (lw > used) used = lw;
        *y += up + down;
        i = fit < l.n && l.p[fit].br ? fit + 1 : fit;
    }
    return used;
}
static int inline_node(const WebNode *n) { return !n->tag || n->s.display == D_INLINE || n->s.display == D_IBLOCK; }
static float flex(Web *w, WebNode *n, float x0, float y0, float cw, float ch, int mode, float *height) {      /* one row; ch < 0: as high as what is inside */
    WebNode *it[32];
    float want[32], sum = 0, can = 0, tall = 0;
    int k = 0;
    for (WebNode *c = n->first; c && k < 32; c = c->next) if (!gone(c) && !away(c) && !blank(c)) it[k++] = c;
    for (int i = 0; i < k; i++) {
        lay(w, it[i], 1e6f, MEASURE);
        want[i] = it[i]->w + (it[i]->tag ? it[i]->s.margin[1] + it[i]->s.margin[3] : 0);
        sum += want[i];
        if (!it[i]->tag || !it[i]->s.minw.set) can += want[i];
    }
    float used = sum;
    if (sum > cw && can > 0) { float cut = (sum - cw) / can; for (int i = 0; i < k; i++) if (!it[i]->tag || !it[i]->s.minw.set) want[i] -= want[i] * cut; used = sum = cw; }
    for (int i = 0; i < k; i++) {
        WebNode *c = it[i];
        Len fixed = c->s.w;
        if (c->tag) c->s.w.set = 0;                           /* the share of the row is its width now */
        lay(w, c, want[i], FILL);
        if (c->tag) c->s.w = fixed;
        float h = c->h + (c->tag ? c->s.margin[0] + c->s.margin[2] : 0);
        if (h > tall) tall = h;
    }
    if (ch >= 0) tall = ch;
    *height = tall;
    if (mode == MEASURE) return used;
    float x = x0 + (n->s.justify == AL_CENTER ? (cw - sum) / 2 : n->s.justify == AL_END ? cw - sum : 0);
    for (int i = 0; i < k; i++) {
        WebNode *c = it[i];
        float m[4] = {0};
        if (c->tag) memcpy(m, c->s.margin, sizeof m);
        if (n->s.align == AL_STRETCH && c->tag && !c->s.h.set) c->h = tall - m[0] - m[2];
        c->x = x + m[3];
        c->y = y0 + m[0] + (n->s.align == AL_CENTER ? (tall - c->h - m[0] - m[2]) / 2 : n->s.align == AL_END ? tall - c->h - m[0] - m[2] : 0);
        x += want[i];
    }
    return used;
}
/* the size of n and the places of what is in it, from n's corner; avail: the room, its margins included */
static void lay(Web *w, WebNode *n, float avail, int mode) {
    Style *s = &n->s;
    n->runs = NULL;
    if (!n->tag) { float y = 0, u = lines(w, n, NULL, NULL, 0, &y, avail, mode); n->w = mode == FILL ? avail : u; n->h = y; return; }
    float ex = edge_x(n), ey = edge_y(n), room = avail - s->margin[1] - s->margin[3] - ex, x0 = s->pad[3] + s->border, y0 = s->pad[0] + s->border;
    if (!strcmp(w->name[n->tag - 1], "img")) {
        Img *m = image(w, web_attr(w, n, "src"), 0);
        n->w = ex + (s->w.set ? px_of(s->w, room) : m ? m->w / m->dense : 0);
        n->h = ey + (s->h.set ? s->h.px : m ? (s->w.set ? (n->w - ex) * m->h / m->w : m->h / m->dense) : 0);
        return;
    }
    float cw = s->w.set ? px_of(s->w, room) : room, used = 0, y = y0, ch = s->h.set && !s->h.pct ? s->h.px : s->h.set && n->up && n->up->s.h.set ? s->h.pct * n->up->s.h.px : -1;
    if (s->maxw.set && cw > px_of(s->maxw, room)) cw = px_of(s->maxw, room);
    if (s->minw.set && cw < px_of(s->minw, room)) cw = px_of(s->minw, room);
    float inner = 0;
    if (s->display == D_FLEX) {
        float h = ch >= 0 ? ch : -1;
        used = flex(w, n, x0, y0, cw, h, mode, &inner);
        if (ch < 0 && s->minh.set && inner < s->minh.px) used = flex(w, n, x0, y0, cw, s->minh.px, mode, &inner);
        for (WebNode *c = n->first; c; c = c->next) if (away(c)) { c->sx = x0; c->sy = y0; }
    } else {
        float gap = 0;
        for (WebNode *c = n->first; c;) {
            if (gone(c)) { c = c->next; continue; }
            if (away(c)) { c->sx = x0; c->sy = y + gap; c = c->next; continue; }
            if (inline_node(c)) {
                WebNode *e = c;
                int any = 0;
                while (e && (gone(e) || away(e) || inline_node(e))) { any |= !gone(e) && !away(e) && !blank(e); if (away(e)) { e->sx = x0; e->sy = y + gap; } e = e->next; }
                if (any) { y += gap; gap = 0; float u = lines(w, n, c, e, x0, &y, cw, mode); if (u > used) used = u; }
                c = e;
                continue;
            }
            y += c->s.margin[0] < 0 ? gap + c->s.margin[0] : gap > c->s.margin[0] ? gap : c->s.margin[0];
            lay(w, c, cw, mode);
            c->x = x0 + c->s.margin[3]; c->y = y;
            y += c->h; gap = c->s.margin[2];
            float u = c->w + c->s.margin[1] + c->s.margin[3];
            if (u > used) used = u;
            c = c->next;
        }
        inner = y + gap - y0;
    }
    if (mode == MEASURE && !s->w.set) {
        cw = used;                                            /* more than the room when something inside cannot be narrower */
        if (s->maxw.set && cw > px_of(s->maxw, room)) cw = px_of(s->maxw, room);
        if (s->minw.set && cw < px_of(s->minw, room)) cw = px_of(s->minw, room);
    }
    if (ch >= 0) inner = ch;
    if (s->minh.set && inner < s->minh.px) inner = s->minh.px;
    n->w = cw + ex; n->h = inner + ey;
}
/* places from the parent's corner become places in the page; what is out of the flow is laid out here, its frame being known */
static void place(Web *w, WebNode *n, float ox, float oy) {
    n->x += ox; n->y += oy;
    if (n->tag && n->s.pos == P_REL) { n->x += n->s.off[3].set ? px_of(n->s.off[3], 0) : 0; n->y += n->s.off[0].set ? px_of(n->s.off[0], 0) : 0; }
    for (Run *r = n->runs; r; r = r->next) { r->x += n->x; r->y += n->y; }
    for (WebNode *c = n->first; c; c = c->next) {
        if (gone(c)) continue;
        if (!away(c)) { place(w, c, n->x, n->y); continue; }
        const WebNode *f = n;
        while (f && (c->s.pos == P_FIXED || f->s.pos == P_STATIC)) f = f->up;
        float fx = f ? f->x + f->s.border : 0, fy = f ? f->y + f->s.border : 0, fw = f ? f->w - 2 * f->s.border : PAGE_W, fh = f ? f->h - 2 * f->s.border : PAGE_H;
        const Len *o = c->s.off;
        float l = px_of(o[3], fw), r = px_of(o[1], fw), t = px_of(o[0], fh), b = px_of(o[2], fh);
        Len h = c->s.h;
        if (o[0].set && o[2].set && !h.set) { c->s.h = (Len){fh - t - b - edge_y(c), 0, 1}; }
        if (o[3].set && o[1].set && !c->s.w.set) lay(w, c, fw - l - r, FILL);
        else {
            lay(w, c, fw - (o[3].set ? l : 0) - (o[1].set ? r : 0), MEASURE);
            if (!c->s.w.set && strcmp(w->name[c->tag - 1], "img")) lay(w, c, c->w + c->s.margin[1] + c->s.margin[3], FILL);
            else if (c->s.w.set) lay(w, c, fw, FILL);
        }
        c->s.h = h;
        c->x = o[3].set ? fx + l + c->s.margin[3] : o[1].set ? fx + fw - r - c->w - c->s.margin[1] : n->x + c->sx + c->s.margin[3];
        c->y = o[0].set ? fy + t + c->s.margin[0] : o[2].set ? fy + fh - b - c->h - c->s.margin[2] : n->y + c->sy + c->s.margin[0];
        place(w, c, 0, 0);
    }
}
static void settle(Web *w) {                                 /* the page's looks and places, if something changed them */
    if (!w->stale || !w->root) return;
    w->stale = 0; w->whole = 1;
    drop(&w->lines);
    cascade(w);
    lay(w, w->root, PAGE_W, FILL);
    w->root->x = w->root->y = 0;
    place(w, w->root, 0, 0);
    w->doc_h = w->body ? w->body->y + w->body->h : 0;
}

/* ---------------------------------------------------------------- what moves */
static float ease(float t) {                                 /* cubic-bezier(.25, .1, .25, 1) */
    float lo = 0, hi = 1, u = t;
    for (int i = 0; i < 14; i++) { float x = 3 * (1 - u) * (1 - u) * u * .25f + 3 * (1 - u) * u * u * .25f + u * u * u; if (x < t) lo = u; else hi = u; u = (lo + hi) / 2; }
    return 3 * (1 - u) * (1 - u) * u * .1f + 3 * (1 - u) * u * u + u * u * u;
}
static float mix(float a, float b, float t) { return a + (b - a) * t; }
typedef struct { float opacity; Xform xf; Grad grad; } Look;
static int look_has(const char *decl, int what, char *v, size_t cap) { return value_of(decl, what == 0 ? "opacity" : what == 1 ? "transform" : "background-image", v, cap); }
static Look look_of(Web *w, const WebNode *n) {
    Look o = {n->s.opacity, n->s.xf, n->s.grad};
    if (n->fade_at >= 0 && n->s.fade > 0) { float t = (float)((w->now - n->fade_at) / n->s.fade); if (t < 1) o.opacity = mix(n->fade_from, o.opacity, ease(t < 0 ? 0 : t)); }
    const Anim *a = &n->s.anim;
    if (!a->name || a->dur <= 0) return o;
    const Frames *f = NULL;
    for (int i = 0; i < w->nframes; i++) if (w->frames[i].name == a->name) f = &w->frames[i];
    double t = w->now - n->anim_at - a->delay;
    if (!f || t < 0) return o;
    double turns = t / a->dur;
    if (a->count >= 0 && turns >= a->count) { if (!a->fill_forwards) return o; turns = 1; } else turns -= floor(turns);
    float at = (float)turns;
    for (int what = 0; what < 3; what++) {
        char v0[400], v1[400], v[400];
        float t0 = 0, t1 = 1;
        int h0 = 0, h1 = 0;
        for (int i = 0; i < f->n; i++) if (look_has(f->k[i].decl, what, v, sizeof v)) {
            if (f->k[i].at <= at) { h0 = 1; t0 = f->k[i].at; memcpy(v0, v, sizeof v0); }
            else if (!h1) { h1 = 1; t1 = f->k[i].at; memcpy(v1, v, sizeof v1); }
        }
        if (!h0 && !h1) continue;
        float p = t1 > t0 ? (at - t0) / (t1 - t0) : 0;
        if (!a->linear) p = ease(p);
        if (what == 0) o.opacity = mix(h0 ? (float)atof(v0) : n->s.opacity, h1 ? (float)atof(v1) : n->s.opacity, p);
        else if (what == 1) {
            Xform x = h0 ? xform_of(v0) : n->s.xf, y = h1 ? xform_of(v1) : n->s.xf;
            o.xf = y.n > x.n ? y : x;
            for (int k = 0; k < OP_N; k++) for (int c = 0; c < 2; c++) o.xf.v[k][c] = mix(x.v[k][c], y.v[k][c], p);
        } else {
            Grad x = h0 ? grad_of(v0) : n->s.grad, y = h1 ? grad_of(v1) : n->s.grad;
            o.grad = p < .5f ? x : y;
            if (x.n == y.n) {
                o.grad.deg = mix(x.deg, y.deg, p);
                for (int k = 0; k < x.n; k++) { o.grad.at[k] = mix(x.at[k], y.at[k], p); o.grad.c[k] = (Col){mix(x.c[k].r, y.c[k].r, p), mix(x.c[k].g, y.c[k].g, p), mix(x.c[k].b, y.c[k].b, p), mix(x.c[k].a, y.c[k].a, p)}; }
            }
        }
    }
    return o;
}
static int frame_of(Web *w, const WebNode *n, const Img *m) { return m->frames ? (int)fmod(floor((w->now - n->shown_at) / m->each), m->frames) : 0; }

/* ---------------------------------------------------------------- paint */
static Mat mul(Mat m, Mat n) { return (Mat){m.a * n.a + m.c * n.b, m.b * n.a + m.d * n.b, m.a * n.c + m.c * n.d, m.b * n.c + m.d * n.d, m.a * n.e + m.c * n.f + m.e, m.b * n.e + m.d * n.f + m.f}; }
static Mat mat_of(const WebNode *n, const Look *l, Mat m) {
    if (!l->xf.n) return m;
    float cx = n->x + n->w / 2, cy = n->y + n->h / 2;
    m = mul(m, (Mat){1, 0, 0, 1, cx, cy});
    for (int i = 0; i < l->xf.n; i++) {
        const float *v = l->xf.v[l->xf.order[i]];
        float c = cosf(v[0] * 0.01745329f), s = sinf(v[0] * 0.01745329f);
        m = mul(m, l->xf.order[i] == OP_MOVE ? (Mat){1, 0, 0, 1, v[0], v[1]} : l->xf.order[i] == OP_SCALE ? (Mat){v[0], 0, 0, v[1], 0, 0} : (Mat){c, s, -s, c, 0, 0});
    }
    return mul(m, (Mat){1, 0, 0, 1, -cx, -cy});
}
static void corner(Poly *p, Mat m, float x, float y) { p->x[p->n] = m.a * x + m.c * y + m.e; p->y[p->n++] = m.b * x + m.d * y + m.f; }
/* the span of a convex shape on the line y */
static int span(const Poly *p, float y, float *a, float *b) {
    float l = 1e9f, r = -1e9f;
    for (int i = 0, j = p->n - 1; i < p->n; j = i++) {
        float y0 = p->y[j], y1 = p->y[i];
        if ((y0 <= y) == (y1 <= y)) continue;
        float x = p->x[j] + (y - y0) / (y1 - y0) * (p->x[i] - p->x[j]);
        if (x < l) l = x;
        if (x > r) r = x;
    }
    if (l > *a) *a = l;
    if (r < *b) *b = r;
    return *a < *b;
}
typedef struct { const Grad *g; const Img *m; Col c; float alpha, bright, ox, oy, sx, sy; int tile; float gx, gy, gw, gh; } Ink;      /* a picture: its texel = (place - o) * s; a gradient: its box */
typedef float V4 __attribute__((vector_size(16)));           /* a pixel: B, G, R, A of 0 to 255, the colours times the alpha */
typedef int32_t I4 __attribute__((vector_size(16)));
typedef uint8_t B4 __attribute__((vector_size(4)));
static V4 pixel(const uint8_t *p) { B4 b; memcpy(&b, p, 4); return __builtin_convertvector(b, V4); }
static V4 colour(float r, float g, float b, float a) { return (V4){b * a, g * a, r * a, 255 * a}; }
static void over(uint8_t *p, V4 c) {
    V4 d = pixel(p);
    d += c - d * (c[3] / 255) + .5f;
    I4 low = d < 255;
    B4 b = __builtin_convertvector((__builtin_convertvector(d, I4) & low) | (255 & ~low), B4);
    memcpy(p, &b, 4);
}
static int below(float v) { int i = (int)v; return i - (v < (float)i); }
static int kept(int i, int n) { return i < 0 ? 0 : i >= n ? n - 1 : i; }
/* the row from l to r: (ux, uy) is the page's place of the first pixel, (dx, dy) the way to the next */
static void row_picture(const Ink *k, uint8_t *p, const float *cov, int l, int r, float ux, float uy, float dx, float dy) {
    const Img *m = k->m;
    float w = (float)m->w, h = (float)m->h, u = (ux - k->ox) * k->sx - .5f, v = (uy - k->oy) * k->sy - .5f, du = dx * k->sx, dv = dy * k->sy;
    V4 tone = {k->bright * k->alpha, k->bright * k->alpha, k->bright * k->alpha, k->alpha};
    if (k->tile) { u -= w * floorf(u / w); v -= h * floorf(v / h); }
    for (int x = l; x <= r; x++, p += 4, u += du, v += dv) {
        if (k->tile) { while (u >= w) u -= w; while (u < 0) u += w; while (v >= h) v -= h; while (v < 0) v += h; }
        if (cov[x] <= 0) continue;
        int x0 = below(u), y0 = below(v), x1 = x0 + 1, y1 = y0 + 1;
        float fu = u - (float)x0, fv = v - (float)y0;
        if (k->tile) { x0 = kept(x0, m->w); y0 = kept(y0, m->h); x1 = x1 >= m->w ? 0 : x1; y1 = y1 >= m->h ? 0 : y1; }
        else { x0 = kept(x0, m->w); x1 = kept(x1, m->w); y0 = kept(y0, m->h); y1 = kept(y1, m->h); }
        const uint8_t *a = m->px + (size_t)y0 * m->w * 4, *b = m->px + (size_t)y1 * m->w * 4;
        V4 c0 = pixel(a + (size_t)x0 * 4), c1 = pixel(b + (size_t)x0 * 4);
        c0 += (pixel(a + (size_t)x1 * 4) - c0) * fu; c1 += (pixel(b + (size_t)x1 * 4) - c1) * fu;
        c0 += (c1 - c0) * fv;
        if (c0[3] > 0) over(p, c0 * tone * cov[x]);
    }
}
typedef struct { float t, dt; int i; } Along;                /* a place on a gradient's line */
static Along along(const Ink *k, float ux, float uy, float dx, float dy) {
    float an = k->g->deg * 0.01745329f, gx = sinf(an), gy = -cosf(an), len = fabsf(k->gw * gx) + fabsf(k->gh * gy);
    return (Along){((ux - k->gx - k->gw / 2) * gx + (uy - k->gy - k->gh / 2) * gy) / len + .5f, (dx * gx + dy * gy) / len, 0};
}
static V4 shade(const Ink *k, Along *l) {
    const Grad *g = k->g;
    while (l->i > 0 && l->t <= g->at[l->i]) l->i--;
    while (l->i < g->n - 1 && l->t > g->at[l->i + 1]) l->i++;
    const Col *p = &g->c[l->i], *q = &g->c[l->i < g->n - 1 ? l->i + 1 : l->i];
    float d = l->i < g->n - 1 ? g->at[l->i + 1] - g->at[l->i] : 0, f = d > 0 ? (l->t - g->at[l->i]) / d : 1;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    return colour(mix(p->r, q->r, f), mix(p->g, q->g, f), mix(p->b, q->b, f), mix(p->a, q->a, f) * k->alpha);
}
static void blend(uint8_t *p, const float *c, float cov) {
    float a = c[3] * cov;
    if (a <= 0) return;
    if (a > 1) a = 1;
    p[0] = (uint8_t)(p[0] + (c[2] - p[0]) * a + .5f); p[1] = (uint8_t)(p[1] + (c[1] - p[1]) * a + .5f); p[2] = (uint8_t)(p[2] + (c[0] - p[2]) * a + .5f);
}
typedef struct { Web *w; const Poly *shape; const Ink *k; Mat m, v; int y0, y1, flat, parts; } Fill;      /* v: the screen's places to the page's, but for m's shift; flat: one colour a row */
static void fill_part(void *arg, int part) {
    const Fill *f = arg;
    const Web *w = f->w;
    const Ink *k = f->k;
    const Mat m = f->m, v = f->v;
    float *cov = w->cov + (size_t)(w->pw + 2) * part;
    int bx0 = w->box[0], bx1 = w->box[2], rows = f->y1 - f->y0;
    for (int y = f->y0 + rows * part / f->parts; y < f->y0 + rows * (part + 1) / f->parts; y++) {
        int l = bx1, r = bx0;
        for (int s = 0; s < SUB; s++) {
            float a = (float)bx0, b = (float)bx1, sy = y + (s + .5f) / SUB;
            int in = span(f->shape, sy, &a, &b);
            for (int i = 0; in && i < w->clips; i++) in = span(&w->clip[i], sy, &a, &b);
            if (!in) continue;
            int ia = (int)a, ib = (int)b;
            if (l > r) { l = ia; r = ib; memset(cov + ia, 0, (size_t)(ib - ia + 1) * sizeof(float)); }
            if (ia < l) { memset(cov + ia, 0, (size_t)(l - ia) * sizeof(float)); l = ia; }
            if (ib > r) { memset(cov + r + 1, 0, (size_t)(ib - r) * sizeof(float)); r = ib; }
            if (ia == ib) { cov[ia] += (b - a) / SUB; continue; }
            cov[ia] += (ia + 1 - a) / SUB;
            for (int x = ia + 1; x < ib; x++) cov[x] += 1.0f / SUB;
            cov[ib] += (b - ib) / SUB;
        }
        if (l > r) continue;
        if (r >= bx1) r = bx1 - 1;
        uint8_t *p = w->out + ((size_t)y * w->pw + l) * 4;
        float px = (l + .5f - m.e), py = (y + .5f - m.f), ux = v.a * px + v.c * py, uy = v.b * px + v.d * py;
        if (k->m) { row_picture(k, p, cov, l, r, ux, uy, v.a, v.b); continue; }
        Along t = k->g ? along(k, ux, uy, v.a, v.b) : (Along){0, 0, 0};
        V4 c = k->g ? shade(k, &t) : colour(k->c.r, k->c.g, k->c.b, k->c.a * k->alpha);
        if (f->flat && c[3] <= 0) continue;
        for (int x = l; x <= r; x++, p += 4, t.t += t.dt) { if (!f->flat) c = shade(k, &t); if (cov[x] > 0) over(p, c * cov[x]); }
    }
}
/* the shape, inside every clip, in this ink; m: the page's places to the screen's */
static void fill(Web *w, const Poly *shape, Mat m, const Ink *k) {
    float top = 1e9f, bot = -1e9f, det = m.a * m.d - m.b * m.c;
    if (k->alpha <= 0 || fabsf(det) < 1e-9f) return;
    Mat v = {m.d / det, -m.b / det, -m.c / det, m.a / det, 0, 0};
    for (int i = 0; i < shape->n; i++) { if (shape->y[i] < top) top = shape->y[i]; if (shape->y[i] > bot) bot = shape->y[i]; }
    int y0 = (int)floorf(top), y1 = (int)ceilf(bot);
    if (y0 < w->box[1]) y0 = w->box[1];
    if (y1 > w->box[3]) y1 = w->box[3];
    if (y0 >= y1) return;
    Fill f = {w, shape, k, m, v, y0, y1, !k->m && (!k->g || fabsf(fmodf(k->g->deg, 180)) < .01f) && m.b == 0 && m.c == 0, 1};
    if (w->share && (y1 - y0) * (w->box[2] - w->box[0]) >= SHARED) { f.parts = PARTS; w->share(fill_part, &f, PARTS); } else fill_part(&f, 0);
}
static void soften(uint8_t *a, int w, int h, float sigma) {      /* three box blurs are a Gaussian's look */
    int r = (int)(sigma * 0.94f + .5f), n = w > h ? w : h;
    if (r < 1) return;
    uint8_t *t = malloc((size_t)n);
    for (int pass = 0; pass < 6; pass++) {
        int along = pass & 1, lines_n = along ? w : h, len = along ? h : w, step = along ? w : 1;
        for (int i = 0; i < lines_n; i++) {
            uint8_t *p = a + (along ? i : i * w);
            int sum = 0;
            for (int j = 0; j < r && j < len; j++) sum += p[j * step];
            for (int j = 0; j < len; j++) { if (j + r < len) sum += p[(j + r) * step]; if (j - r - 1 >= 0) sum -= p[(j - r - 1) * step]; t[j] = (uint8_t)(sum / (2 * r + 1)); }
            for (int j = 0; j < len; j++) p[j * step] = t[j];
        }
    }
    free(t);
}
static uint64_t hash(uint64_t h, const void *p, size_t n) { for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *)p)[i]) * 1099511628211ull; return h; }
static void bits_drop(Web *w, int glyphs) {                   /* glyphs: only the pictures */
    for (Bits **q = &w->bits; *q;) { Bits *b = *q; if (glyphs && !b->rgba) { q = &b->next; continue; } *q = b->next; free(b->a); free(b->rgba); free(b); w->nbits--; }
}
static const Bits *text_bits(Web *w, const Font *f, const char *t, float px, float blur) {
    int q[2] = {(int)(px * 16 + .5f), (int)(blur * 8 + .5f)};
    uint64_t key = hash(hash(hash(14695981039346656037ull, &f->name, sizeof f->name), q, sizeof q), t, strlen(t));
    for (Bits *b = w->bits; b; b = b->next) if (b->key == key) return b;
    if (w->nbits > 600) bits_drop(w, 0);
    Bits *b = calloc(1, sizeof *b);
    b->next = w->bits; w->bits = b; w->nbits++; b->key = key;
    float k = stbtt_ScaleForMappingEmToPixels(&f->f, px), pen = 0;
    int pad = (int)(blur * 1.5f) + 2, up = (int)(f->asc * px * 1.3f) + 2, down = (int)(f->desc * px * 1.3f) + 2, before = 0;
    b->w = (int)width_of(f, t, px) + 2 * pad + (int)(px * .5f); b->h = up + down + 2 * pad; b->x = -pad - (int)(px * .15f); b->y = -up - pad;
    b->a = calloc(1, (size_t)b->w * b->h);
    uint8_t *one = malloc((size_t)b->w * b->h);
    while (*t) {
        int g = stbtt_FindGlyphIndex(&f->f, utf8(&t)), adv, lsb, x0, y0, x1, y1;
        if (before) pen += k * stbtt_GetGlyphKernAdvance(&f->f, before, g);
        float at = pen - b->x, sub = at - floorf(at);
        stbtt_GetGlyphBitmapBoxSubpixel(&f->f, g, k, k, sub, 0, &x0, &y0, &x1, &y1);
        int gx = (int)floorf(at) + x0, gy = y0 - b->y, gw = x1 - x0, gh = y1 - y0;
        if (gw > 0 && gh > 0 && gx >= 0 && gy >= 0 && gx + gw <= b->w && gy + gh <= b->h) {
            stbtt_MakeGlyphBitmapSubpixel(&f->f, one, gw, gh, gw, k, k, sub, 0, g);
            for (int y = 0; y < gh; y++) for (int x = 0; x < gw; x++) { uint8_t *p = b->a + (size_t)(gy + y) * b->w + gx + x; int v = *p + one[y * gw + x]; *p = (uint8_t)(v > 255 ? 255 : v); }
        }
        stbtt_GetGlyphHMetrics(&f->f, g, &adv, &lsb);
        pen += adv * k; before = g;
    }
    free(one);
    if (blur > 0) soften(b->a, b->w, b->h, blur / 2);
    return b;
}
static void bits_draw(Web *w, const Bits *b, float x, float y, Col c, float alpha) {
    int x0 = (int)floorf(x + .5f) + b->x, y0 = (int)floorf(y + .5f) + b->y;
    float k[4] = {c.r, c.g, c.b, c.a * alpha};
    for (int j = y0 < w->box[1] ? w->box[1] - y0 : 0; j < b->h && y0 + j < w->box[3]; j++) for (int i = x0 < w->box[0] ? w->box[0] - x0 : 0; i < b->w && x0 + i < w->box[2]; i++) {
        uint8_t *p = w->out + ((size_t)(y0 + j) * w->pw + x0 + i) * 4;
        if (b->rgba) { const uint8_t *s = b->rgba + ((size_t)j * b->w + i) * 4; if (s[3]) blend(p, (float[]){s[0], s[1], s[2], alpha}, s[3] / 255.0f); }
        else { uint8_t a = b->a[(size_t)j * b->w + i]; if (a) blend(p, k, a / 255.0f); }
    }
}
static const Bits *glyph_bits(Web *w, unsigned code, int side) {
    uint64_t key = hash(hash(77, &code, sizeof code), &side, sizeof side);
    for (Bits *b = w->bits; b; b = b->next) if (b->key == key) return b;
    Bits *b = calloc(1, sizeof *b);
    b->next = w->bits; w->bits = b; w->nbits++; b->key = key; b->w = b->h = side; b->rgba = calloc(1, (size_t)side * side * 4);
    if (!w->glyph || !w->glyph(code, side, b->rgba)) memset(b->rgba, 0, (size_t)side * side * 4);
    return b;
}
static void grow(float *b, float x0, float y0, float x1, float y1) { if (x0 < b[0]) b[0] = x0; if (y0 < b[1]) b[1] = y0; if (x1 > b[2]) b[2] = x1; if (y1 > b[3]) b[3] = y1; }
static void bounds(Poly p, float *b) { for (int i = 0; i < p.n; i++) grow(b, p.x[i], p.y[i], p.x[i], p.y[i]); }
static int before(const WebNode *a, const WebNode *b) {      /* the order of siblings: below the flow, the flow, above it */
    #define LEVEL(n) (!(n)->tag || (n)->s.pos == P_STATIC ? 0 : (n)->s.has_z && (n)->s.z < 0 ? (n)->s.z * 2 : (n)->s.z * 2 + 1)
    return LEVEL(a) < LEVEL(b);
}
/* n and what is in it. boxes: nothing is painted, every node's box on the screen goes to bb and what moves tells if it changed. */
static void paint(Web *w, WebNode *n, Mat m, float alpha, float bright, int boxes) {
    if (gone(n)) return;
    Look l = look_of(w, n);
    if (n->tag && n->s.pos == P_FIXED) m = mul(m, (Mat){1, 0, 0, 1, 0, w->scroll});
    if (n->tag) m = mat_of(n, &l, m);
    alpha *= n->tag ? l.opacity : 1; bright *= n->tag ? n->s.bright : 1;
    if (!boxes && (alpha <= 0 || n->bb[2] <= w->box[0] || n->bb[0] >= w->box[2] || n->bb[3] <= w->box[1] || n->bb[1] >= w->box[3])) return;
    Img *pic = NULL;
    Poly shape = {.n = 0};
    corner(&shape, m, n->x, n->y); corner(&shape, m, n->x + n->w, n->y); corner(&shape, m, n->x + n->w, n->y + n->h); corner(&shape, m, n->x, n->y + n->h);
    if (n->tag && n->tag == NAME(w, "img")) pic = image(w, web_attr(w, n, "src"), 0);
    int clips = w->clips, shown = !n->s.hidden || !n->tag;
    if (boxes) {
        n->bb[0] = n->bb[1] = 1e9f; n->bb[2] = n->bb[3] = -1e9f;
        bounds(shape, n->bb);
        float s = w->scale;
        for (const Run *r = n->runs; r; r = r->next) {
            float x = m.a * r->x + m.e, y = m.d * r->y + m.f, g = 24 * s;
            grow(n->bb, x - g, y - r->fs * 1.4f * s - g, x + (r->text ? run_width(w, r->style, r->text) : r->fs) * s + g, y + r->fs * .5f * s + g);
        }
        int f = pic ? frame_of(w, n, pic) : 0;
        n->look = hash(hash(hash(hash(1, &alpha, sizeof alpha), &m, sizeof m), &f, sizeof f), &l.grad, sizeof l.grad);
        n->drawn = 1;
    } else {
        if (n->s.clip_n > 2 && w->clips < MAX_CLIPS) {
            Poly *c = &w->clip[w->clips++];
            c->n = 0;
            for (int i = 0; i < n->s.clip_n; i++) corner(c, m, n->x + px_of(n->s.clip[i][0], n->w), n->y + px_of(n->s.clip[i][1], n->h));
        }
        if (shown && n->tag) {
            Ink k = {.alpha = alpha, .bright = 1, .gx = n->x, .gy = n->y, .gw = n->w, .gh = n->h};
            if (n->s.radius > 0) { shape.n = 0; for (int i = 0; i < MAX_POINTS; i++) corner(&shape, m, n->x + n->w / 2 * (1 + cosf(i * 6.2831853f / MAX_POINTS)), n->y + n->h / 2 * (1 + sinf(i * 6.2831853f / MAX_POINTS))); }
            if (n->s.bg.a > 0) { k.c = n->s.bg; fill(w, &shape, m, &k); }
            Img *tile = n->s.img_bg ? image(w, w->name[n->s.img_bg - 1], 1) : NULL;
            if (tile) { Ink t = k; t.m = tile; t.tile = 1; t.sx = t.sy = 1; t.ox = n->x + n->s.bgx; t.oy = n->y + n->s.bgy; fill(w, &shape, m, &t); }
            if (l.grad.n) { k.g = &l.grad; fill(w, &shape, m, &k); k.g = NULL; }
            float b = n->s.border;
            if (b > 0) {
                k.c = n->s.border_col;
                float r[4][4] = {{0, 0, n->w, b}, {0, n->h - b, n->w, n->h}, {0, b, b, n->h - b}, {n->w - b, b, n->w, n->h - b}};
                for (int i = 0; i < 4; i++) { Poly q = {.n = 0}; corner(&q, m, n->x + r[i][0], n->y + r[i][1]); corner(&q, m, n->x + r[i][2], n->y + r[i][1]); corner(&q, m, n->x + r[i][2], n->y + r[i][3]); corner(&q, m, n->x + r[i][0], n->y + r[i][3]); fill(w, &q, m, &k); }
            }
            if (pic) {
                float x = n->x + n->s.pad[3], y = n->y + n->s.pad[0], pw = n->w - edge_x(n), ph = n->h - edge_y(n);
                Poly q = {.n = 0};
                corner(&q, m, x, y); corner(&q, m, x + pw, y); corner(&q, m, x + pw, y + ph); corner(&q, m, x, y + ph);
                frame_show(pic, frame_of(w, n, pic));
                Ink t = {.m = pic, .alpha = alpha, .bright = bright, .ox = x, .oy = y, .sx = pic->w / pw, .sy = pic->h / ph};
                if (pw > 0 && ph > 0) fill(w, &q, m, &t);
            }
        }
        float s = sqrtf(fabsf(m.a * m.d - m.b * m.c));
        for (const Run *r = n->runs; r; r = r->next) {
            const Style *st = &r->style->s;
            if (st->hidden) continue;
            float x = m.a * r->x + m.c * r->y + m.e, y = m.b * r->x + m.d * r->y + m.f;
            if (r->glyph) { int side = (int)(r->fs * s + .5f); bits_draw(w, glyph_bits(w, r->glyph, side), x, y - side * .86f, st->col, alpha); continue; }
            Font *f = font_ready(w, st->font);
            if (!f) continue;
            for (int i = st->shadows - 1; i >= 0; i--) bits_draw(w, text_bits(w, f, r->text, r->fs * s, st->shadow[i].blur * s), x + st->shadow[i].x * s, y + st->shadow[i].y * s, st->shadow[i].c, alpha);
            bits_draw(w, text_bits(w, f, r->text, r->fs * s, 0), x, y, st->col, alpha);
        }
    }
    WebNode *kid[128];
    int kids = 0;
    for (WebNode *c = n->first; c && kids < 128; c = c->next) {
        if (gone(c)) continue;
        int i = kids++;
        for (; i > 0 && before(c, kid[i - 1]); i--) kid[i] = kid[i - 1];
        kid[i] = c;
    }
    for (int i = 0; i < kids; i++) {
        paint(w, kid[i], m, alpha, bright, boxes);
        if (boxes) grow(n->bb, kid[i]->bb[0], kid[i]->bb[1], kid[i]->bb[2], kid[i]->bb[3]);
    }
    w->clips = clips;
}
int web_paint(Web *w, uint8_t *bgra, int width, int height, double now) {
    w->now = now;
    if (!w->root) return 0;
    settle(w);
    if (width != w->pw || height != w->ph) { w->pw = width; w->ph = height; w->whole = 1; bits_drop(w, 0); free(w->cov); w->cov = malloc(((size_t)width + 2) * PARTS * sizeof(float)); }
    if (w->scroll != w->now_scroll) { w->now_scroll = w->scroll; w->whole = 1; }
    float s = (float)width / PAGE_W < (float)height / PAGE_H ? (float)width / PAGE_W : (float)height / PAGE_H, ox = (width - PAGE_W * s) / 2, oy = (height - PAGE_H * s) / 2;
    Mat m = {s, 0, 0, s, ox, oy - w->scroll * s};
    w->scale = s; w->out = bgra; w->clips = 0;
    int dirty[MAX_DIRTY][4], n = 0;
    size_t count = 0;
    for (WebNode *q = w->root; q; q = q->flow) count++;
    typedef struct { float bb[4]; uint64_t look; } Was;
    Was *was = w->whole ? NULL : malloc(count * sizeof *was);
    size_t i = 0;
    if (was) for (WebNode *q = w->root; q; q = q->flow, i++) { memcpy(was[i].bb, q->bb, sizeof q->bb); was[i].look = q->look; }
    paint(w, w->root, m, 1, 1, 1);
    int page[4] = {(int)floorf(ox), (int)floorf(oy), (int)ceilf(ox + PAGE_W * s), (int)ceilf(oy + PAGE_H * s)};
    if (page[0] < 0) page[0] = 0;
    if (page[1] < 0) page[1] = 0;
    if (page[2] > width) page[2] = width;
    if (page[3] > height) page[3] = height;
    if (w->whole) { memcpy(dirty[n++], page, sizeof page); for (size_t k = 3; k < (size_t)width * height * 4; k += 4) { bgra[k - 3] = bgra[k - 2] = bgra[k - 1] = 0; bgra[k] = 255; } }
    else {
        const WebNode *inside = NULL;                         /* what is in a box that moved is painted with it */
        i = 0;
        for (WebNode *q = w->root; q; q = q->flow, i++) {
            if (was[i].look == q->look || !q->drawn || (inside && web_inside(q, inside))) continue;
            inside = q;
            float b[4];
            memcpy(b, was[i].bb, sizeof b);
            grow(b, q->bb[0], q->bb[1], q->bb[2], q->bb[3]);
            int d[4] = {(int)floorf(b[0]) - 1, (int)floorf(b[1]) - 1, (int)ceilf(b[2]) + 1, (int)ceilf(b[3]) + 1};
            for (int c = 0; c < 2; c++) { if (d[c] < page[c]) d[c] = page[c]; if (d[c + 2] > page[c + 2]) d[c + 2] = page[c + 2]; }
            if (d[0] >= d[2] || d[1] >= d[3]) continue;
            for (int k = 0; k < n; k++) {                     /* boxes that meet become one */
                if (d[0] >= dirty[k][2] || d[2] <= dirty[k][0] || d[1] >= dirty[k][3] || d[3] <= dirty[k][1]) continue;
                for (int c = 0; c < 2; c++) { if (dirty[k][c] < d[c]) d[c] = dirty[k][c]; if (dirty[k][c + 2] > d[c + 2]) d[c + 2] = dirty[k][c + 2]; }
                memcpy(dirty[k], dirty[--n], sizeof d);
                k = -1;
            }
            if (n == MAX_DIRTY) { memcpy(dirty[0], page, sizeof page); n = 1; break; }
            memcpy(dirty[n++], d, sizeof d);
        }
    }
    free(was);
    w->whole = 0;
    for (int k = 0; k < n; k++) {
        memcpy(w->box, dirty[k], sizeof w->box);
        for (int y = w->box[1]; y < w->box[3]; y++) for (int x = w->box[0]; x < w->box[2]; x++) { uint8_t *p = bgra + ((size_t)y * width + x) * 4; p[0] = p[1] = p[2] = 0; p[3] = 255; }
        if (w->body && w->body->s.bg.a > 0) { Poly q = {.n = 0}; corner(&q, (Mat){1, 0, 0, 1, 0, 0}, (float)page[0], (float)page[1]); corner(&q, (Mat){1, 0, 0, 1, 0, 0}, (float)page[2], (float)page[1]); corner(&q, (Mat){1, 0, 0, 1, 0, 0}, (float)page[2], (float)page[3]); corner(&q, (Mat){1, 0, 0, 1, 0, 0}, (float)page[0], (float)page[3]); Ink k2 = {.c = w->body->s.bg, .alpha = 1}; fill(w, &q, (Mat){1, 0, 0, 1, 0, 0}, &k2); }
        paint(w, w->root, m, 1, 1, 0);
    }
    return n > 0;
}

/* ---------------------------------------------------------------- the page for its owner */
Web *web_new(WebGlyph *glyph, WebPicture *picture, WebShare *share) { Web *w = calloc(1, sizeof *w); w->glyph = glyph; w->picture = picture; w->share = share; return w; }
static void img_free(Img *m) { free(m->path); free(m->file); free(m->frame); free(m->px); free(m->strip); free(m); }
static void page_drop(Web *w) {
    drop(&w->page); drop(&w->lines);
    w->root = w->body = w->tail = NULL;
    w->rules = w->nframes = 0;
    w->scroll = w->now_scroll = 0;
}
void web_free(Web *w) {
    if (!w) return;
    page_drop(w);
    bits_drop(w, 0);
    while (w->imgs) { Img *m = w->imgs; w->imgs = m->next; img_free(m); }
    for (int i = 0; i < w->fonts; i++) { free(w->font[i].data); free(w->font[i].path); }
    for (int i = 0; i < w->names; i++) free(w->name[i]);
    free(w->name); free(w->rule); free(w->frames); free(w->cov); free(w);
}
int web_open(Web *w, const char *file, double now) {
    size_t n;
    char *t = (char *)read_file(file, &n), dir[1000];
    snprintf(dir, sizeof dir, "%.*s", (int)(strrchr(file, '/') - file), file);
    int ok = t && web_text(w, t, dir, now);
    free(t);
    return ok;
}
int web_text(Web *w, const char *t, const char *dir, double now) {
    char css[1200];
    page_drop(w);
    if (!strstr(t, "<body")) return 0;
    snprintf(w->dir, sizeof w->dir, "%s", dir);
    w->now = now;
    for (const char *p = t; (p = strstr(p, "rel=\"stylesheet\"")); p++) {
        const char *h = strstr(p, "href=\"");
        char ref[300];
        if (!h) break;
        snprintf(ref, sizeof ref, "%.*s", (int)strcspn(h + 6, "\""), h + 6);
        path_of(w->dir, ref, css, sizeof css);
        sheet(w, css);
    }
    html(w, t);
    for (WebNode *q = w->root; q; q = q->flow) q->shown_at = now;
    w->stale = 1;
    return 1;
}
void web_style(Web *w, const char *css) { rules(w, css); w->stale = 1; }
void web_glyphs_changed(Web *w) {
    bits_drop(w, 1);
    for (Img **q = &w->imgs; *q;) { Img *m = *q; if (!m->strip) { q = &m->next; continue; } *q = m->next; img_free(m); }
    w->whole = 1;
}
WebNode *web_id(Web *w, const char *id) { int k = NAME(w, id); for (WebNode *n = w->root; n; n = n->flow) if (n->id == k) return n; return NULL; }
WebNode *web_next(Web *w, WebNode *after, const char *cls) {
    int k = cls ? NAME(w, cls) : 0;
    for (WebNode *n = after ? after->flow : w->root; n; n = n->flow) if (n->tag && (!k || is(n, k))) return n;
    return NULL;
}
WebNode *web_parent(WebNode *n) { return n->up; }
int web_inside(const WebNode *n, const WebNode *of) { for (n = n->up; n; n = n->up) if (n == of) return 1; return 0; }
const char *web_attr(Web *w, const WebNode *n, const char *name) { int k = NAME(w, name); for (int i = 0; n && i < n->nattr; i++) if (n->attr[i].name == k) return n->attr[i].value; return NULL; }
static Attr *attr(Web *w, WebNode *n, const char *name) { int k = NAME(w, name); for (int i = 0; i < n->nattr; i++) if (n->attr[i].name == k) return &n->attr[i]; return NULL; }
void web_set_attr(Web *w, WebNode *n, const char *name, const char *value) {
    if (!n) return;
    Attr *a = attr(w, n, name);
    if (a && !strcmp(a->value, value)) return;
    if (!a) { if (n->nattr == 10) return; a = &n->attr[n->nattr++]; a->name = NAME(w, name); }
    a->value = copy(&w->page, value, strlen(value));
    if (!strcmp(name, "src")) n->shown_at = w->now;
    if (!strcmp(name, "src") || !strcmp(name, "style")) w->stale = 1;
}
int web_has(Web *w, const WebNode *n, const char *cls) { return n && is(n, NAME(w, cls)); }
void web_class(Web *w, WebNode *n, const char *cls, int on) {
    int k = NAME(w, cls);
    if (!n || is(n, k) == (on != 0)) return;
    if (on && n->ncls < 12) n->cls[n->ncls++] = k;
    else if (!on) for (int i = 0; i < n->ncls; i++) if (n->cls[i] == k) { n->cls[i] = n->cls[--n->ncls]; break; }
    w->stale = 1;
}
void web_set_text(Web *w, WebNode *n, const char *utf) {
    if (!n) return;
    WebNode *t = n->first && !n->first->tag ? n->first : NULL;
    if (t && !strcmp(t->text, utf)) return;
    if (!t) t = node_new(w, n, 0);
    t->text = copy(&w->page, utf, strlen(utf));
    w->stale = 1;
}
int web_box(Web *w, WebNode *n, float b[4]) {
    if (!n) return 0;
    settle(w);
    for (const WebNode *u = n; u; u = u->up) if (gone(u)) return 0;
    if (n->s.hidden) return 0;
    b[0] = n->x; b[1] = n->y; b[2] = n->w; b[3] = n->h;
    return 1;
}
float web_scroll_max(Web *w) { settle(w); return w->doc_h > PAGE_H ? w->doc_h - PAGE_H : 0; }
void web_scroll(Web *w, float to) { float m = web_scroll_max(w); w->scroll = to < 0 ? 0 : to > m ? m : to; }
void web_replay(Web *w, WebNode *n, double now) { (void)w; if (n) n->shown_at = now; }
