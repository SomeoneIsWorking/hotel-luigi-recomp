/* The two screens of the port the game has none for, the first start (nvn_vk_draw.c) and too few controllers (nnhid.c): pages of the port's own (screens/), painted by webdoc.c with
 * the style sheets, pictures and fonts of the Guide's document. Without that document they are plain: the port's font on red. */
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nnpad.h"
#include "webdoc.h"
#include "xbox_art.h"
#include "art/xbox_art.h"

int prompts_picture(unsigned code, int side, uint8_t *rgba);
const unsigned char *pcmenu_font(void);
int pcmenu_cover_begin(void), pcmenu_cover_size(int *w, int *h);
void pcmenu_cover_show(const uint8_t *bgra, int w, int h, int changed), pcmenu_cover_end(void);
const char *guide_root(char *out, size_t cap);             /* guide.c: the document's folder, NULL: there is none */
extern volatile LONG g_display_close;

/* ccache does not see a change in an #embed file: edit this file too, or run once with CCACHE_RECACHE=1. */
static const char k_frame[] = {
#embed "screens/frame.html" suffix(, 0)
}, k_plain[] = {
#embed "screens/plain.html" suffix(, 0)
}, k_css[] = {
#embed "screens/screens.css" suffix(, 0)
}, k_shaders[] = {
#embed "screens/shaders.html" suffix(, 0)
}, k_controllers[] = {
#embed "screens/controllers.html" suffix(, 0)
};
#define APPEAR_S 0.2                                       /* as the Guide's pages open */
#define TARGET_S 1.2

static double seconds_now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / (double)f.QuadPart; }
static uint8_t *picture(const char *name, WebArt *a) {
    enum { DENSE = 3, W = 176 * DENSE, H = 130 * DENSE };
    float w, h;
    int art = !strcmp(name, "pad") ? XA_gamepad_front : !strcmp(name, "keyboard") ? XA_keyboard : -1;
    if (art < 0) return NULL;
    uint8_t *out = calloc(H, (size_t)W * 4);
    xbox_art_ink(art, &w, &h);
    xbox_art_draw(out, W, H, art, W / 2.0f, H / 2.0f, fminf(W / w, H / h));
    *a = (WebArt){W, H, 1, 1, DENSE};
    return out;
}
static Web *screen_open(const char *title, const char *content, const char *left, const char *right, double now) {
    char root[1024], page[16384];
    const char *dir = guide_root(root, sizeof root);
    Web *w = web_new(prompts_picture, picture, NULL);
    snprintf(page, sizeof page, dir ? k_frame : k_plain, title, content, left, right);
    web_font(w, pcmenu_font());
    web_text(w, page, dir ? dir : ".", now);
    web_style(w, k_css);
    return w;
}
static void on(Web *w, const char *id, const char *cls, int v) { web_class(w, web_id(w, id), cls, v); }

/* ---------------------------------------------------------------- the first start */
static struct { Web *w; int percent, seconds; } S;
/* what is done of the shaders (0..100) and the seconds left (-1: not known), into BGRA that keeps the picture before; one thread */
void shaders_screen_paint(uint8_t *bgra, int w, int h, int percent, int seconds) {
    char t[48];
    double now = seconds_now();
    if (!S.w) {
        S.w = screen_open("Preparing Shaders", k_shaders, "", "First Start", now);
        S.percent = S.seconds = -2;
    }
    seconds = seconds < 0 ? -1 : seconds < 60 ? (seconds + 10) / 10 * 10 : (seconds + 59) / 60 * 60;      /* in steps: it is a guess */
    if (percent != S.percent) {
        S.percent = percent;
        snprintf(t, sizeof t, "%d", percent); web_set_text(S.w, web_id(S.w, "percent"), t);
        snprintf(t, sizeof t, "width: %d%%", percent); web_set_attr(S.w, web_id(S.w, "fill"), "style", t);
    }
    if (seconds != S.seconds) {
        S.seconds = seconds;
        if (seconds < 0) snprintf(t, sizeof t, "Working out the time left");
        else if (seconds < 60) snprintf(t, sizeof t, "About %d seconds left", seconds);
        else snprintf(t, sizeof t, "About %d minute%s left", seconds / 60, seconds == 60 ? "" : "s");
        web_set_text(S.w, web_id(S.w, "left"), t);
    }
    web_paint(S.w, bgra, w, h, now);
}
void shaders_screen_end(void) { web_free(S.w); S.w = NULL; }

/* ---------------------------------------------------------------- too few controllers */
typedef struct { int need, backed; int (*connected)(uint32_t); int (*back)(void); } Wait;
static void slots(Web *w, const Wait *a, int have, unsigned here) {
    static const char *const NTH[] = {"a", "a second", "a third", "a fourth", "a fifth", "a sixth", "a seventh", "an eighth"};
    char id[16], t[80];
    on(w, "slots", "is-many", a->need > 4);
    for (int i = 0; i < 8; i++) {
        snprintf(id, sizeof id, "slot-%d", i + 1);
        on(w, id, "is-hidden", i >= a->need && !(here >> i & 1));
        on(w, id, "is-here", here >> i & 1);
        int pad = nnpad_player_name(i, t, sizeof t), keys = here >> i & 1 && !pad && nnpad_keyboard_player() == i;
        snprintf(id, sizeof id, "pic-%d", i + 1);
        web_set_attr(w, web_id(w, id), "src", keys ? "keyboard" : "pad");
        snprintf(id, sizeof id, "name-%d", i + 1);
        if (!(here >> i & 1)) snprintf(t, sizeof t, "Not Connected");
        else if (!pad) snprintf(t, sizeof t, "%s", keys ? "Keyboard" : "Connected");
        web_set_text(w, web_id(w, id), t);
    }
    if (a->need - have == 1) snprintf(t, sizeof t, "Connect %s controller to go on.", NTH[have]); else snprintf(t, sizeof t, "Connect %d more controllers to go on.", a->need - have);
    web_set_text(w, web_id(w, "ask"), t);
}
static DWORD WINAPI wait_run(LPVOID arg) {
    Wait *a = arg;
    double start = seconds_now();
    char root[1024];
    Web *w = screen_open("Connect Controllers", k_controllers, guide_root(root, sizeof root) ? "<div class=\"l-left-footer\"><div class=\"footer-label\"><div class=\"footer-key-message f-message\"><div class=\"key-B\">\xEE\x83\xA1</div> <span>Back</span></div></div></div>" : "<div class=\"plain-back\">\xEE\x83\xA1 Back</div>", "Controllers", start);
    uint8_t *px = NULL;
    int W = 0, H = 0, family = -1, held = a->back(), shown = -1, stage = 0;
    on(w, "target", "is-appeared", 0); on(w, "bg-parts", "is-animation", 0);
    for (; w && !g_display_close; Sleep(16)) {
        int have = 0, cw, ch, b = a->back(), f = nnpad_button_prompts() * 2 + nnpad_prompts_by_letter();
        unsigned here = 0;
        double now = seconds_now();
        for (uint32_t i = 0; i < 8; i++) if (a->connected(i)) { have++; here |= 1u << i; }
        if (have >= a->need) break;
        if (b && !held) { a->backed = 1; break; }          /* the press that opened the screen does not count */
        held = b;
        if ((int)here != shown) { shown = (int)here; slots(w, a, have, here); }
        if (f != family) { family = f; web_glyphs_changed(w); }
        if (!stage && now - start >= APPEAR_S) { stage = 1; on(w, "target", "is-appear-anim", 1); }
        if (stage == 1 && now - start >= APPEAR_S + TARGET_S) { stage = 2; on(w, "target", "is-appear-anim", 0); on(w, "target", "is-appeared", 1); on(w, "bg-parts", "is-animation", 1); }
        if (!pcmenu_cover_size(&cw, &ch)) continue;
        if (cw != W || ch != H) { free(px); px = malloc((size_t)cw * ch * 4); W = cw; H = ch; }
        pcmenu_cover_show(px, W, H, web_paint(w, px, W, H, now));
    }
    free(px);
    web_free(w);
    return 0;
}
/* covers the held game until `need` players have a controller (0) or one of them goes back (1) */
int controllers_screen(int need, int (*connected)(uint32_t), int (*back)(void)) {
    Wait a = {need, 0, connected, back};
    while (!pcmenu_cover_begin()) { if (g_display_close) return 1; Sleep(16); }
    HANDLE th = CreateThread(NULL, 0, wait_run, &a, 0, NULL);      /* a stack of its own, as the Guide */
    if (th) { WaitForSingleObject(th, INFINITE); CloseHandle(th); }
    pcmenu_cover_end();
    return a.backed || !th;
}
