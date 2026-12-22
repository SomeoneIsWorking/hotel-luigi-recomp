/* A page of the game's Guide (HTML, CSS, WebP, WOFF), laid out and painted on the CPU: the part of the web those pages use.
 * The pages' scripts are not run; guide.c does what they do. Lengths are in the page's 1280 x 720 units. */
#pragma once
#include <stdint.h>

typedef struct Web Web;
typedef struct WebNode WebNode;
/* the picture of a button glyph (U+E0xx) of the console's font, side x side RGBA, not premultiplied; 0 = none */
typedef int WebGlyph(unsigned code, int side, uint8_t *rgba);

/* the picture that takes the place of the file `name` (no folder, no ending), RGBA in malloc's memory: `frames` of w x h below each
 * other, each `each` seconds, `dense` pixels to a length of the page; NULL = the file's own */
typedef struct { int w, h, frames; float each, dense; } WebArt;
typedef uint8_t *WebPicture(const char *name, WebArt *art);

/* runs part(arg, 0) to part(arg, n - 1), at once if it can, and returns when all have ended; NULL = one after the other */
typedef void WebShare(void (*part)(void *arg, int i), void *arg, int n);

Web *web_new(WebGlyph *glyph, WebPicture *picture, WebShare *share);
void web_free(Web *w);
int web_open(Web *w, const char *html, double now);        /* the page in this file instead of the one before; 0 = cannot be read */
int web_text(Web *w, const char *html, const char *dir, double now);      /* a page from memory, its files looked up from the folder dir */
void web_style(Web *w, const char *css);                     /* rules after the page's own */
void web_font(Web *w, const unsigned char *sfnt);             /* the font of text whose own cannot be read; the bytes stay the caller's */
void web_glyphs_changed(Web *w);                             /* the glyphs and pictures of the two callbacks are to be asked for again */

WebNode *web_id(Web *w, const char *id);
WebNode *web_next(Web *w, WebNode *after, const char *cls);  /* in the page's order, NULL the first; cls: only with this class */
WebNode *web_parent(WebNode *n);
int web_inside(const WebNode *n, const WebNode *of);
const char *web_attr(Web *w, const WebNode *n, const char *name);    /* NULL: it has none */
void web_set_attr(Web *w, WebNode *n, const char *name, const char *value);
void web_set_text(Web *w, WebNode *n, const char *utf8);
int web_has(Web *w, const WebNode *n, const char *cls);
void web_class(Web *w, WebNode *n, const char *cls, int on);  /* n may be NULL */
int web_box(Web *w, WebNode *n, float box[4]);                /* x, y, width, height; 0 = not shown */
void web_scroll(Web *w, float to);
float web_scroll_max(Web *w);
void web_replay(Web *w, WebNode *n, double now);              /* an animated picture from its first frame */

/* the page as it is at `now` (seconds) into bgra, w x h; only what changed since the last call for the same size. 0 = nothing did */
int web_paint(Web *w, uint8_t *bgra, int width, int height, double now);
