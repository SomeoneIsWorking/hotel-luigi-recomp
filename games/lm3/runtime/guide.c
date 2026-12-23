/* The Guide of the pause menu and of the ScareScraper: the game's own pages (an HTML document of the player's package, unpacked by
 * `hlbuild guide` to targets/guide beside targets/romfs), painted by webdoc.c over the held game (pcmenu.c pcmenu_cover_*).
 * What the pages' scripts do on the console is done here, page by page. The buttons on them are the ones in use (prompts.c). */
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx_options.h"
#include "nnpad.h"
#include "webdoc.h"

int prompts_picture(unsigned code, int side, uint8_t *rgba);
void plat_sound(const char *path, float volume);
int pcmenu_cover_begin(void), pcmenu_cover_size(int *w, int *h);
void pcmenu_cover_show(const uint8_t *bgra, int w, int h, int changed), pcmenu_cover_end(void), pcmenu_note(const char *t);
void pcmenu_mouse_at(int *x, int *y, int *down);
int display_mouse_wheel_take(void);
void nnhid_menu_read(uint64_t *buttons, int *lx, int *ly);
int nnhid_menu_key(int vk);
extern volatile LONG g_display_close;                      /* display.c: the window is being closed */

enum { OWNER = 1, KING_BOO = 2, VACUUM = 4, DARK_LIGHT = 8, GADD = 16, PLUNGER = 32, GOOIGI = 64, TOWER = 128, SHOP = 256, TV = 512 };      /* what the player has met: the game's flags */
enum { UP = 1, DOWN, LEFT, RIGHT };
#define HIDE_S 0.2                                         /* the scripts' waits, in seconds */
#define APPEAR_S 0.2
#define TARGET_S 1.2
#define LEAVE_S 0.85                                       /* the sights have closed; the console waits for its sound as well */
#define FADE_S 1.1
#define LOAD_S 0.4
#define PAGE_S 0.6

static struct {
    Web *w;
    char root[1024], lang[16], page[24], first[24], next[24];
    int flags, tab, text, message, seen_family, open;      /* tab: the ScareScraper's; text: the prologue's */
    double now, at, leave_at, video_at, video_from, text_at;      /* at: the page opened; leave_at: it goes; 0 = not */
    int gone, leaving_fade;
    WebNode *focus, *about, *video;
    char focus_of[8][40]; int depth;                       /* the chosen link of each page left behind */
    char seen_video[32][24]; int seen;
} G;

static WebNode *id(const char *s) { return web_id(G.w, s); }
static void on(const char *node, const char *cls, int v) { web_class(G.w, id(node), cls, v); }
static void sound(const char *name) {
    char p[1100];
    snprintf(p, sizeof p, "%s/audio/%s.wav", G.root, name);
    plat_sound(p, gfx_options()->volume);
}

/* ---------------------------------------------------------------- the pictures of buttons being pressed */
typedef struct { const char *name; struct { unsigned code; char how; } part[2]; } Press;      /* how: p pressed, m moved aside, h held */
static const Press PRESS[] = {
    {"catch_ghost1", {{0xe0e0, 'p'}}}, {"catch_ghost2", {{0xe101, 'm'}, {0xe0e7, 'h'}}}, {"catch_ghost3", {{0xe0e0, 'p'}, {0xe0e7, 'h'}}},
    {"dark_light1", {{0xe0e2, 'h'}}}, {"dark_light2", {{0xe0e7, 'h'}}}, {"guigi1", {{0xe105, 'p'}}}, {"guigi2", {{0xe105, 'p'}}}, {"guigi3", {{0xe105, 'p'}}},
    {"jump2", {{0xe0e6, 'h'}, {0xe0e7, 'h'}}}, {"plunger1", {{0xe0e3, 'p'}}}, {"plunger2", {{0xe101, 'm'}, {0xe0e7, 'h'}}}, {"plunger3", {{0xe0e0, 'p'}, {0xe0e7, 'h'}}},
    {"switch1", {{0xe0e0, 'p'}}}, {"throw_item1", {{0xe0e7, 'h'}}}, {"throw_item2", {{0xe101, 'm'}}}, {"throw_item3", {{0xe0e6, 'h'}}},
};
static uint8_t *picture(const char *name, WebArt *a) {
    enum { DENSE = 3, W = 143 * DENSE, H = 52 * DENSE, SIDE = 42 * DENSE, STEP = 3 * DENSE, FRAMES = 2, CROSS = 20 * DENSE, BAR = 3 * DENSE };
    const Press *p = PRESS;
    while (p < PRESS + sizeof PRESS / sizeof PRESS[0] && strcmp(p->name, name)) p++;
    if (p == PRESS + sizeof PRESS / sizeof PRESS[0]) return NULL;
    uint8_t *out = calloc(FRAMES, (size_t)W * H * 4), *one = malloc((size_t)SIDE * SIDE * 4);
    int two = p->part[1].code != 0, wide = two ? 2 * SIDE + CROSS + 4 * STEP : SIDE;
    for (int i = 0; i <= two; i++) {
        memset(one, 0, (size_t)SIDE * SIDE * 4);
        prompts_picture(p->part[i].code, SIDE, one);
        for (int f = 0; f < FRAMES; f++) {
            int x = (W - wide) / 2 + i * (wide - SIDE) + (p->part[i].how == 'm' ? f ? STEP : -STEP : 0), y = (H - SIDE) / 2 + (p->part[i].how == 'p' ? f ? STEP : -STEP : 0);
            for (int j = 0; j < SIDE; j++) if (y + j >= 0 && y + j < H) memcpy(out + (((size_t)f * H + y + j) * W + x) * 4, one + (size_t)j * SIDE * 4, SIDE * 4);
        }
    }
    for (int f = 0; two && f < FRAMES; f++) for (int j = -CROSS / 2; j < CROSS / 2; j++) for (int i = -CROSS / 2; i < CROSS / 2; i++) if (abs(i) < BAR / 2 + 1 || abs(j) < BAR / 2 + 1) out[(((size_t)f * H + H / 2 + j) * W + W / 2 + i) * 4 + 3] = 255;
    free(one);
    *a = (WebArt){W, H, FRAMES, 0.5f, DENSE};
    return out;
}

/* ---------------------------------------------------------------- links and what they show */
static int inside_shown(WebNode *n) { float b[4]; return web_box(G.w, n, b); }
static int can_choose(WebNode *n) { const char *t = web_attr(G.w, n, "tabindex"); return t && atoi(t) >= 0 && inside_shown(n); }
static WebNode *link_after(WebNode *n) { do n = web_next(G.w, n, NULL); while (n && !can_choose(n)); return n; }
/* what link `n` tells of: "about-…" or "guide-img-…" for "btn-…" */
static WebNode *told_by(WebNode *n, const char *head) {
    const char *s = web_attr(G.w, n, "data-content-id");
    char b[100];
    if (!s) s = web_attr(G.w, n, "id");
    if (!s || strncmp(s, "btn-", 4)) return NULL;
    snprintf(b, sizeof b, "%s-%s", head, s + 4);
    return id(b);
}
static int seen_video(const char *v, int add) {
    for (int i = 0; i < G.seen; i++) if (!strcmp(G.seen_video[i], v)) return 1;
    if (add && G.seen < 32) snprintf(G.seen_video[G.seen++], sizeof G.seen_video[0], "%s", v);
    return 0;
}
static int is_page(const char *p) { return !strcmp(G.page, p); }
static WebNode *message_at(int i) { WebNode *n = NULL; do { do n = web_next(G.w, n, "guide-message"); while (n && !web_inside(n, G.about)); } while (n && i--); return n; }
static void message_choose(int i) {                        /* the sentence the video shows, and its buttons */
    WebNode *n = message_at(i);
    const char *v = web_attr(G.w, n, "data-video");
    char ref[80];
    if (!v) return;
    web_class(G.w, message_at(G.message), "is-selected", 0);
    G.message = i;
    web_class(G.w, n, "is-selected", 1);
    snprintf(ref, sizeof ref, "../../video/%s.webp", v);
    web_set_attr(G.w, id("guide-button-img"), "src", ref);
}
static void focus(WebNode *n, int quiet) {
    if (!n || n == G.focus) return;
    if (!quiet) sound("cursor");
    if (G.focus) web_class(G.w, web_parent(G.focus), "is-focused", 0);
    G.focus = n;
    web_class(G.w, web_parent(n), "is-focused", 1);
    WebNode *about = told_by(n, "about");
    if (!about) return;
    if (is_page("action")) for (int i = 0; G.about && i < 8; i++) web_class(G.w, message_at(i), "is-selected", 0);
    web_class(G.w, G.about, "is-hidden", 1);
    web_class(G.w, about, "is-hidden", 0);
    G.about = about;
    G.video = NULL;
    if (is_page("action")) {
        const char *v = web_attr(G.w, about, "data-video");
        int hide = !v || !strcmp(v, "hide");
        G.message = 0;
        message_choose(0);
        on("video", "is-hidden", hide); on("video-filter", "is-hidden", !hide);
        if (!hide && !seen_video(v, 0)) on("video-guide-wrapper", "is-appear", 0);
        if (hide) on("video-guide-wrapper", "is-appear", 0);
        G.video_at = hide ? 0 : G.now + (seen_video(v, 0) ? 0 : LOAD_S);
        G.video_from = 0;
    } else if (is_page("tower")) {
        G.video = told_by(n, "guide-img");
        G.video_at = G.video ? G.now + (web_has(G.w, G.video, "is-appear") ? 0 : LOAD_S) : 0;
    }
}
static void video_tick(void) {
    if (G.video_at && G.now >= G.video_at) {
        G.video_at = 0;
        if (is_page("tower")) {
            const char *r = web_attr(G.w, G.video, "ref");
            if (r) web_set_attr(G.w, G.video, "src", r);
            web_replay(G.w, G.video, G.now);
            web_class(G.w, G.video, "is-appear", 1);
        } else {
            const char *v = web_attr(G.w, G.about, "data-video");
            char ref[80];
            snprintf(ref, sizeof ref, "../../video/%s.webp", v);
            web_set_attr(G.w, id("video"), "src", ref);
            web_replay(G.w, id("video"), G.now);
            seen_video(v, 1);
            on("video-guide-wrapper", "is-appear", 1);
            G.video_from = G.now;
        }
    }
    if (is_page("action") && G.video_from > 0) {           /* the sentences follow the video, counted in its 15 pictures a second */
        int count = 0, frame = (int)((G.now - G.video_from) * 15), last = 0, now = 0;
        for (WebNode *m; (m = message_at(count)); count++) {
            const char *f = web_attr(G.w, m, "data-video-switch-frame");
            last = f ? atoi(f) : 0;
            if (frame >= last) now = count + 1;
        }
        if (count && frame >= last) { G.video_from = G.now; web_replay(G.w, id("video"), G.now); now = 0; }
        if (count && now != G.message) message_choose(now);
    }
}

/* ---------------------------------------------------------------- the pages */
static void lock_link(const char *node) { WebNode *n = id(node); web_set_attr(G.w, n, "tabindex", "-1"); web_class(G.w, n, "is-inactive", 1); }
static void known(int have, const char *button, const char *shown, const char *filter) {      /* a tile of something the player may not have met */
    if (have) { on(shown, "is-visibility-hidden", 0); return; }
    web_set_attr(G.w, id(button), "data-content-id", "btn-hide");
    on(filter, "is-hidden", 0);
}
static void classes(const char *cls, const char *drop) { for (WebNode *n = NULL; (n = web_next(G.w, n, cls));) web_class(G.w, n, drop, 0); }
static void glyphs(const char *cls, const char *utf) { for (WebNode *n = NULL; (n = web_next(G.w, n, cls));) web_set_text(G.w, n, utf); }
static void tab_show(int t, int quiet) {
    static const char *const PAGE[3] = {"how-to-play", "trap", "item"}, *const FIRST[3] = {"btn-how-to-play-purpose", "btn-trap-fake-door", "btn-item-hyper-strobe"};
    char about[40];
    for (int i = 0; i < 3; i++) { snprintf(about, sizeof about, "about-%s", PAGE[i]); on(about, "is-hidden", i != t); on(PAGE[i], "is-focused", i == t); }
    on("key-L", "is-visibility-hidden", t == 0); on("key-R", "is-visibility-hidden", t == 2);
    G.tab = t;
    focus(id(FIRST[t]), quiet);
}
static void text_show(int t) {
    char b[24];
    for (int i = 1; i <= 4; i++) {
        snprintf(b, sizeof b, "bg-%d", i); on(b, "is-hidden", i != t);
        snprintf(b, sizeof b, "prologue-%d", i); on(b, "is-hidden", i != t);
        snprintf(b, sizeof b, "indicator-%d", i); on(b, "is-current-page", i == t);
    }
    G.text = t; G.text_at = G.now;
}
static void questions(const char *tag, int have) {
    char cls[32];
    snprintf(cls, sizeof cls, "tag-%s", tag);
    for (WebNode *n = NULL; (n = web_next(G.w, n, cls));) for (WebNode *c = NULL; (c = web_next(G.w, c, NULL));) {
        if (web_parent(c) != n) continue;
        if (web_has(G.w, c, "filter")) web_class(G.w, c, "is-hidden", have);
        else if (web_has(G.w, c, "qa-btn")) { web_class(G.w, c, "is-hidden", !have); web_class(G.w, c, "is-visibility-hidden", 0); }
    }
}
static int page_open(const char *page) {
    char p[1200];
    snprintf(p, sizeof p, "%s/html/%s/%s.html", G.root, G.lang, page);
    snprintf(G.page, sizeof G.page, "%s", page);
    G.focus = G.about = G.video = NULL;
    G.at = G.now; G.leave_at = 0; G.gone = 0; G.open = 0; G.video_at = G.video_from = 0;
    if (!web_open(G.w, p, G.now)) return 0;
    glyphs("key-B", "\xEE\x83\xA1"); glyphs("key-L", "\xEE\x83\xA4"); glyphs("key-R", "\xEE\x83\xA5");
    int f = G.flags;
    if (is_page("index")) {
        static const struct { const char *name; int need; } E[] = {{"action", VACUUM}, {"tower", TOWER}, {"shop", SHOP}};
        for (int i = 0; i < 3; i++) {
            char b[40];
            int have = (f & E[i].need) != 0;
            snprintf(b, sizeof b, "%s-inactive-message", E[i].name);
            on(b, have ? "is-hidden" : "is-visibility-hidden", have);
            if (!have) { lock_link(E[i].name); continue; }
            snprintf(b, sizeof b, "%s-active-message", E[i].name);
            on(b, "is-hidden", 0);
        }
    } else if (is_page("action")) {
        known(f & DARK_LIGHT, "btn-find", "thumbnail-find", "filter-find");
        known(f & GOOIGI, "btn-support-character", "thumbnail-support-character", "filter-support-character");
        known(f & PLUNGER, "btn-plunger", "thumbnail-plunger", "filter-plunger");
    } else if (is_page("character")) {
        known(f & OWNER, "btn-owner", "", "owner-filter");
        if (f & OWNER) classes("owner-img", "is-visibility-hidden");
        known(f & KING_BOO, "btn-theresa", "theresa-img", "theresa-filter");
        classes(f & KING_BOO ? "post-theresa-message" : "prev-theresa-message", "is-hidden");
        classes(f & KING_BOO ? "post-theresa-img" : "prev-theresa-img", "is-hidden");
        known(f & GADD, "btn-oyama", "oyama-img", "oyama-filter");
        known(f & GOOIGI, "btn-support-character", "support-character-img", "support-character-filter");
    } else if (is_page("prologue")) {
        on(f & OWNER ? "prologue-text-3" : "filter-3", "is-hidden", 0); if (f & OWNER) on("bg-3", "is-visibility-hidden", 0);
        on(f & KING_BOO ? "prologue-text-4" : "filter-4", "is-hidden", 0); if (f & KING_BOO) on("bg-4", "is-visibility-hidden", 0);
        text_show(1);
    } else if (is_page("qa")) {
        questions("owner", f & OWNER); questions("vacuum", f & VACUUM); questions("support-character", f & GOOIGI); questions("plunger", f & PLUNGER);
        questions("tower", f & TOWER); questions("shop", f & SHOP); questions("tv", f & TV);
        if (f & KING_BOO) for (WebNode *n = NULL; (n = web_next(G.w, n, "question-icon"));) for (WebNode *u = web_parent(n); u; u = web_parent(u)) if (web_has(G.w, u, "tag-theresa")) web_set_attr(G.w, n, "src", "../../img/qa_hotel.webp");
        on("main-content", "is-visibility-hidden", 0);
        web_style(G.w, ".l-main-content { padding: 30px 226px 80px 30px; }");      /* E. Gadd sits over the page's right side, on the console over the text as well */
    }
    if (is_page("tower")) tab_show(0, 1);
    else if (!is_page("prologue") && !is_page("qa")) {
        WebNode *back = G.focus_of[G.depth][0] ? id(G.focus_of[G.depth]) : NULL;
        focus(back && can_choose(back) ? back : link_after(NULL), 1);
    }
    if (G.depth || is_page("prologue")) on("main-content", "is-transparent", 0);
    return 1;
}
static void leave(const char *next, const char *how) {     /* next "": the guide closes */
    if (G.leave_at) return;
    sound(how);
    G.leaving_fade = is_page("prologue") || !strcmp(next, "prologue");
    snprintf(G.next, sizeof G.next, "%s", next);
    G.leave_at = G.now + (G.leaving_fade ? FADE_S : LEAVE_S);
    if (G.leaving_fade) { on("bg-parts", "is-animation", 0); on("fade-mask", "is-fade-out", 1); }
}
static void choose(void) {
    static const struct { const char *id; int need; } GATE[] = {{"action", VACUUM}, {"qa", VACUUM}, {"tower", TOWER}, {"shop", SHOP}};
    const char *ref = G.focus && is_page("index") ? web_attr(G.w, G.focus, "ref") : NULL, *me = G.focus ? web_attr(G.w, G.focus, "id") : NULL;
    char next[24];
    if (!ref || strncmp(ref, "./", 2)) return;
    snprintf(next, sizeof next, "%.*s", (int)strcspn(ref + 2, "."), ref + 2);
    for (size_t i = 0; i < sizeof GATE / sizeof GATE[0]; i++) if (!strcmp(GATE[i].id, next) && !(G.flags & GATE[i].need)) return;
    if (me) snprintf(G.focus_of[G.depth], sizeof G.focus_of[0], "%s", me);
    web_class(G.w, G.focus, "is-selected", 1);
    leave(next, "fixed");
}
static void go(int dir) {                                  /* to the nearest link that way */
    float a[4], b[4], best = 1e9f;
    WebNode *to = NULL;
    if (!G.focus || !web_box(G.w, G.focus, a)) return;
    float ax = a[0] + a[2] / 2, ay = a[1] + a[3] / 2;
    for (WebNode *n = link_after(NULL); n; n = link_after(n)) {
        if (n == G.focus || !web_box(G.w, n, b)) continue;
        float dx = b[0] + b[2] / 2 - ax, dy = b[1] + b[3] / 2 - ay, along = dir == LEFT ? -dx : dir == RIGHT ? dx : dir == UP ? -dy : dy;
        int across = dir == LEFT || dir == RIGHT;
        float over = across ? fmaxf(a[1], b[1]) - fminf(a[1] + a[3], b[1] + b[3]) : fmaxf(a[0], b[0]) - fminf(a[0] + a[2], b[0] + b[2]);      /* below 0: they face each other */
        if (along < 20 || (across && over >= 0)) continue;
        float cost = along + (over > 0 ? over * 3 : 0) + fabsf(across ? dy : dx) * 0.2f;
        if (cost < best) { best = cost; to = n; }
    }
    focus(to, 0);
}
/* one step of the guide; 0: it is closed */
static int tick(int dir, int held, int ok, int back, int l, int r, float px, float py, int moved, int click, int wheel, double dt) {
    double t = G.now - G.at;
    int family = nnpad_button_prompts() * 2 + nnpad_prompts_by_letter();
    if (family != G.seen_family) { G.seen_family = family; web_glyphs_changed(G.w); }
    if (!G.open && t >= APPEAR_S) { G.open = 1; on("main-content", "is-transparent", 0); on("target", "is-appear-anim", 1); }
    if (G.open == 1 && t >= APPEAR_S + TARGET_S && !G.leave_at) { G.open = 2; on("target", "is-appear-anim", 0); on("target", "is-appeared", 1); on("bg-parts", "is-animation", 1); }
    if (G.leave_at) {
        double left = G.leave_at - G.now;
        if (!G.leaving_fade && !G.gone && left <= LEAVE_S - HIDE_S) {
            G.gone = 1;
            on("bg-parts", "is-hidden", 1); on("main-content", G.next[0] ? "is-visibility-hidden" : "is-hidden", 1);
            on("target", "is-appear-anim", 0); on("target", "is-appeared", 0); on("target", "is-vanish", 1);
        }
        if (left > 0) return 1;
        if (!G.next[0]) return 0;
        if (strcmp(G.next, G.first)) G.depth++; else G.depth = 0;
        return page_open(G.next);
    }
    video_tick();
    if (!G.open) return 1;
    if (back) { if (is_page("qa")) on("scroll-indicator", "is-dismiss", 1); leave(is_page(G.first) ? "" : G.first, "cancel"); return 1; }
    if (is_page("qa")) {
        static float at;
        float max = web_scroll_max(G.w);
        if (t < 0.1 + APPEAR_S) at = 0;
        float was = at;
        int way = held ? held : dir;                       /* dir alone: a tap that ended before this picture */
        at += (float)((way == DOWN) - (way == UP)) * 600 * (held ? (float)dt : 0.1f) - wheel * 90;
        at = at < 0 ? 0 : at > max ? max : at;
        if (at != was) { web_scroll(G.w, at); on("scroll-indicator", "is-dismiss", 1); }
        return 1;
    }
    if (is_page("prologue")) {
        int step = (dir == RIGHT || r || (click && px > 640)) - (dir == LEFT || l || (click && px <= 640));
        if (step && G.now - G.text_at >= PAGE_S && G.text + step >= 1 && G.text + step <= 4) { sound("cursor"); text_show(G.text + step); }
        return 1;
    }
    if (is_page("tower") && (l || r) && G.tab + r - l >= 0 && G.tab + r - l <= 2) { tab_show(G.tab + r - l, 0); return 1; }
    if (moved || click) for (WebNode *n = link_after(NULL); n; n = link_after(n)) {
        float b[4];
        if (!web_box(G.w, n, b) || px < b[0] || py < b[1] || px >= b[0] + b[2] || py >= b[1] + b[3]) continue;
        focus(n, 0);
        ok |= click;
        break;
    }
    if (dir) go(dir);
    if (ok) choose();
    return 1;
}
/* ---------------------------------------------------------------- the threads that paint with the guide's */
static struct {
    SRWLOCK lock;
    CONDITION_VARIABLE more, done;
    void (*part)(void *, int); void *arg;
    int n, next, left, over;                               /* parts, the next one to take, the ones not ended; over: the guide closes */
} P = {.lock = SRWLOCK_INIT, .more = CONDITION_VARIABLE_INIT, .done = CONDITION_VARIABLE_INIT};
static int part_take(int wait) {                           /* holding the lock */
    while (P.next >= P.n) { if (!wait || P.over) return -1; SleepConditionVariableSRW(&P.more, &P.lock, INFINITE, 0); }
    return P.next++;
}
static void parts_run(int wait) {
    AcquireSRWLockExclusive(&P.lock);
    for (int i; (i = part_take(wait)) >= 0;) {
        ReleaseSRWLockExclusive(&P.lock);
        P.part(P.arg, i);
        AcquireSRWLockExclusive(&P.lock);
        if (!--P.left) WakeConditionVariable(&P.done);
    }
    ReleaseSRWLockExclusive(&P.lock);
}
static DWORD WINAPI helper(LPVOID arg) { (void)arg; parts_run(1); return 0; }
static void share(void (*part)(void *, int), void *arg, int n) {
    AcquireSRWLockExclusive(&P.lock);
    P.part = part; P.arg = arg; P.next = 0; P.n = P.left = n;
    WakeAllConditionVariable(&P.more);
    ReleaseSRWLockExclusive(&P.lock);
    parts_run(0);
    AcquireSRWLockExclusive(&P.lock);
    while (P.left) SleepConditionVariableSRW(&P.done, &P.lock, INFINITE, 0);
    ReleaseSRWLockExclusive(&P.lock);
}
static double seconds(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / (double)f.QuadPart; }
/* ---------------------------------------------------------------- the pad and the keys, on a thread of their own: a press during a slow picture counts */
enum { OK = 1, BACK = 2, L = 4, R = 8, CLICK = 16 };
static struct { volatile LONG pressed, step, held, over; } K;      /* pressed, step (a direction): since they were last taken */
static DWORD WINAPI input(LPVOID arg) {
    LONG was = OK | BACK | L | R | CLICK;
    int was_dir = 0;
    double repeat = 0;
    (void)arg;
    while (!K.over) {
        uint64_t b;
        int lx, ly, mx, my, md;
        nnhid_menu_read(&b, &lx, &ly);
        pcmenu_mouse_at(&mx, &my, &md);
        int up = (b >> 13 & 1) || ly > 16000 || nnhid_menu_key(VK_UP), down = (b >> 15 & 1) || ly < -16000 || nnhid_menu_key(VK_DOWN), left = (b >> 12 & 1) || lx < -16000 || nnhid_menu_key(VK_LEFT), right = (b >> 14 & 1) || lx > 16000 || nnhid_menu_key(VK_RIGHT);
        int dir = up ? UP : down ? DOWN : left ? LEFT : right ? RIGHT : 0;
        LONG now = ((b & 1) || nnhid_menu_key(VK_RETURN) || nnhid_menu_key(VK_SPACE) ? OK : 0) | ((b >> 1 & 1) || nnhid_menu_key(VK_ESCAPE) || nnhid_menu_key(VK_BACK) ? BACK : 0)
            | ((b >> 6 & 1) || nnhid_menu_key('Q') ? L : 0) | ((b >> 7 & 1) || nnhid_menu_key('E') ? R : 0) | (md && mx >= 0 ? CLICK : 0);
        double t = seconds();
        if (dir && (dir != was_dir || t >= repeat)) { InterlockedExchange(&K.step, dir); repeat = t + (dir != was_dir ? 0.4 : 0.12); }
        InterlockedExchange(&K.held, dir);
        InterlockedOr(&K.pressed, now & ~was);
        was = now; was_dir = dir;
        Sleep(8);
    }
    return 0;
}
static DWORD WINAPI run(LPVOID arg) {
    uint8_t *px = NULL;
    int w = 0, h = 0, mx0 = -2, my0 = -2, shots = 0;
    double before = seconds(), paint = 0, worst = 0;
    (void)arg;
    G.now = before;
    int live = page_open(G.first);
    while (live && !g_display_close) {
        int mx, my, md, W, H;
        double now = seconds(), dt = now - before;
        before = G.now = now;
        if (pcmenu_cover_size(&W, &H)) {
            if (W != w || H != h) { free(px); px = malloc((size_t)W * H * 4); w = W; h = H; }
            float s = fminf(W / 1280.0f, H / 720.0f);
            LONG p = InterlockedExchange(&K.pressed, 0);
            pcmenu_mouse_at(&mx, &my, &md);
            live = tick((int)InterlockedExchange(&K.step, 0), (int)K.held, p & OK, p & BACK, (p & L) != 0, (p & R) != 0, (mx - (W - 1280 * s) / 2) / s, (my - (H - 720 * s) / 2) / s, mx >= 0 && mx0 >= -1 && (mx != mx0 || my != my0), p & CLICK, display_mouse_wheel_take(), dt);
            mx0 = mx; my0 = my;
            if (live) {
                double t0 = seconds();
                int changed = web_paint(G.w, px, W, H, G.now);
                double cost = seconds() - t0;
                if (changed) { shots++; paint += cost; if (cost > worst) worst = cost; }
                pcmenu_cover_show(px, W, H, changed);
            }
        }
        double rest = 1.0 / 60 - (seconds() - now);
        Sleep(rest > 0.001 ? (DWORD)(rest * 1000) : 1);
    }
    printf("guide: closed; %d pictures, %.1f ms each, at most %.0f ms\n", shots, shots ? paint * 1000 / shots : 0, worst * 1000);
    free(px);
    return 0;
}
static void ended(HANDLE th) { if (th) { WaitForSingleObject(th, INFINITE); CloseHandle(th); } }
/* the folder of the Guide's document; NULL: the setup has not unpacked it */
const char *guide_root(char *out, size_t cap) {
    const char *rom = getenv("HL_ROMFS");
    snprintf(out, cap, "%s/../guide/html-document/htmlcontents.htdocs", rom && rom[0] ? rom : "../romfs");
    return GetFileAttributesA(out) == INVALID_FILE_ATTRIBUTES ? NULL : out;
}
/* `page`: what the game asks its browser for, "…html/EUen/index.html?ctrl=…&flags=…"; returns when the player has closed it */
void guide_show(const char *page) {
    const char *l = NULL, *q = strchr(page, '?'), *flags = q ? strstr(q, "flags=") : NULL;
    for (const char *p = page; (p = strstr(p, "html/")); p++) l = p + 5;
    printf("guide: %s\n", page);
    memset(&G, 0, sizeof G);
    if (!l || strcspn(l, "/") >= sizeof G.lang || strcspn(l, "/") == strlen(l)) return;
    snprintf(G.lang, sizeof G.lang, "%.*s", (int)strcspn(l, "/"), l);
    l += strcspn(l, "/") + 1;
    snprintf(G.first, sizeof G.first, "%.*s", (int)strcspn(l, ".?"), l);
    G.flags = flags ? (int)strtol(flags + 6, NULL, 2) : 0x3ff;
    if (!guide_root(G.root, sizeof G.root)) {
        printf("guide: its pages are not in %s\n", G.root);
        pcmenu_note("The Guide's pages are missing: run the setup again");
        return;
    }
    if (!pcmenu_cover_begin()) return;
    enum { HELPERS = 5 };
    HANDLE help[HELPERS];
    P.over = 0;
    for (int i = 0; i < HELPERS; i++) help[i] = CreateThread(NULL, 0, helper, NULL, 0, NULL);      /* (none: the guide's thread does it all) */
    G.w = web_new(prompts_picture, picture, share);
    memset((void *)&K, 0, sizeof K);
    HANDLE keys = CreateThread(NULL, 0, input, NULL, 0, NULL);
    ended(CreateThread(NULL, 0, run, NULL, 0, NULL));      /* a stack of its own: the game's thread for this has a small one */
    InterlockedExchange(&K.over, 1);
    ended(keys);
    AcquireSRWLockExclusive(&P.lock);
    P.over = 1;
    WakeAllConditionVariable(&P.more);
    ReleaseSRWLockExclusive(&P.lock);
    for (int i = 0; i < HELPERS; i++) ended(help[i]);
    web_free(G.w);
    G.w = NULL;
    pcmenu_cover_end();
}
