/* What the port's pages of the game's Settings hold (port_pages.h; shown by settings_pages.c in the game library).
 * Every row is an option of the PC menu (pcmenu_rows.h), but the hints of E. Gadd, which are the game's. */
#include <stdio.h>
#include <string.h>
#include "plat.h"
#include "gfx_options.h"
#include "pcmenu_rows.h"
#include "port_pages.h"

int nnpad_button_prompts(void);                             /* nnpad_sdl.c: 4 = keyboard and mouse */
__declspec(dllimport) extern const PortPages *volatile game_port_pages;
__declspec(dllimport) extern volatile int game_hints, game_hints_turn;

typedef enum { PLAIN, FULLSCREEN, HEIGHT, QUALITY, PERCENT, HINTS, ACTION, BUTTON, KEY, DO } How;      /* how a row's value is said and changed */
typedef struct { const char *label, *key; How how; int (*shown)(void); } Item;
enum { PAGES = 6, ITEMS = 6, BUTTONS = 16, KEYS = 25, SURE_MS = 4000 };
static int upscaling(void) { return pcmenu_row_at(pcmenu_row("upscaler")) > 0; }
static int hints_given(void) { return game_hints != 0; }
static int on_pad(void) { return nnpad_button_prompts() != 4; }
static int on_mouse(void) { return !on_pad(); }
static const struct { const char *name; Item item[ITEMS]; } PAGE[PAGES] = {
    {"Display", {{"Full Screen", "window", FULLSCREEN, NULL}, {"Resolution", "resolution_scale", HEIGHT, NULL}, {"Frame Rate", "frame_rate", PLAIN, NULL}}},
    {"Upscaling", {{"Upscaling", "upscaler", PLAIN, NULL}, {"Quality", "upscaler_preset", QUALITY, upscaling}, {"Frame Generation", "frame_generation", PLAIN, upscaling}}},
    {"Sound", {{"Volume", "volume", PERCENT, NULL}}},
    {"Camera", {{"Invert Left/Right", "invert_camera_x", PLAIN, on_pad}, {"Invert Up/Down", "invert_camera_y", PLAIN, on_pad}, {"Stick Dead Zone", "deadzone", PERCENT, on_pad},
                {"Mouse Speed", "mouse_sensitivity", PLAIN, on_mouse}}},
    /* a button's or key's row is counted from the first one's; the row above chooses it */
    {"Buttons", {{"Action", "bind_strobulb", ACTION, on_pad}, {"Button", "bind_strobulb", BUTTON, on_pad}, {"All Buttons", "bind_preset", DO, on_pad},
                 {"Action", "kb_strobulb", ACTION, on_mouse}, {"Key", "kb_strobulb", KEY, on_mouse}, {"All Keys", "kb_reset", DO, on_mouse}}},
    {"Game", {{"Health and Money", "hud", PLAIN, NULL}, {"Hints from E. Gadd", NULL, HINTS, hints_given}, {"Quit to Desktop", "quit", DO, NULL}}},
};

static const Item *item_of(int page, int row) {
    for (const Item *it = PAGE[page].item; it < PAGE[page].item + ITEMS && it->label; it++)
        if ((!it->shown || it->shown()) && !row--) return it;
    return NULL;
}
static const char *page_name(int page) { return PAGE[page].item[0].key && !strcmp(PAGE[page].item[0].key, "bind_strobulb") && on_mouse() ? "Keys" : PAGE[page].name; }
static int g_action[2];                                     /* the action chosen, of the buttons and of the keys */
static const Item *g_sure;                                  /* asked once; the next press does it */
static ULONGLONG g_sure_at;
static int sure(const Item *it) { return g_sure == it && GetTickCount64() - g_sure_at < SURE_MS; }
static int *action_of(void) { return &g_action[on_mouse()]; }
static int option_of(const Item *it) { return pcmenu_row(it->key) + (it->how == ACTION || it->how == BUTTON || it->how == KEY ? *action_of() : 0); }
static int page_row(int page, int row, PortRow *out) {
    const Item *it = item_of(page, row);
    if (!it) return 0;
    snprintf(out->label, sizeof out->label, "%s", it->label);
    if (it->how == HINTS) {
        snprintf(out->value, sizeof out->value, "%s", game_hints == 2 ? "On" : "Off");
        out->less = game_hints == 1;
        out->more = game_hints == 2;
        return 1;
    }
    int i = option_of(it), at = pcmenu_row_at(i);
    if (it->how == ACTION) {
        snprintf(out->value, sizeof out->value, "%s", pcmenu_row_label(i));
        out->less = *action_of() > 0;
        out->more = *action_of() < (on_mouse() ? KEYS : BUTTONS) - 1;
        return 1;
    }
    if (it->how == KEY || it->how == DO) {
        snprintf(out->value, sizeof out->value, "%s", it->how == KEY ? pcmenu_row_waits(i) ? "Press a Key" : pcmenu_row_name(i) : sure(it) ? "Are You Sure?" : !strcmp(it->key, "quit") ? "Quit" : "Reset");
        out->less = 0;
        out->more = 1;
        return 1;
    }
    out->less = pcmenu_row_next(i, -1) >= 0;
    out->more = pcmenu_row_next(i, 1) >= 0;
    if (it->how == FULLSCREEN) {
        snprintf(out->value, sizeof out->value, "%s", at > 0 ? "On" : "Off");
        out->more = out->more && at <= 0;
    } else if (it->how == HEIGHT && strncmp(pcmenu_row_name(i), "Match", 5) != 0) snprintf(out->value, sizeof out->value, "%dp", pcmenu_row_height(i));
    else if (it->how == HEIGHT) snprintf(out->value, sizeof out->value, "Match Display");
    else if (it->how == QUALITY) snprintf(out->value, sizeof out->value, "%.*s", at ? (int)strcspn(pcmenu_row_name(i), "(") : 4, at ? pcmenu_row_name(i) : "Best");
    else {
        const char *s = pcmenu_row_name(i);
        size_t n = 0;
        for (; *s && n < sizeof out->value - 1; s++) if (it->how != PERCENT || *s != ' ') out->value[n++] = *s;
        out->value[n] = 0;
    }
    return 1;
}
static void page_press(int page, int row) {
    const Item *it = item_of(page, row);
    if (it && it->how == KEY) pcmenu_row_press(option_of(it));
    else if (it && it->how == DO && sure(it)) { g_sure = NULL; pcmenu_row_press(option_of(it)); }
    else if (it && it->how == DO) { g_sure = it; g_sure_at = GetTickCount64(); }
}
static void page_step(int page, int row, int dir) {
    const Item *it = item_of(page, row);
    if (!it) return;
    if (it->how == ACTION) { *action_of() += dir; return; }
    if (it->how == KEY || it->how == DO) { page_press(page, row); return; }
    if (it->how == HINTS) { game_hints_turn = dir > 0 ? 1 : 2; return; }
    int i = option_of(it), at = pcmenu_row_at(i);
    pcmenu_row_set(i, it->how == FULLSCREEN && at > 0 ? 0 : pcmenu_row_next(i, dir));
}
static const PortPages PAGES_OF_PORT = {"PC Settings", PAGES, page_name, page_row, page_step, page_press, pcmenu_rows_open, pcmenu_rows_close};
void port_pages_ready(void) { game_port_pages = &PAGES_OF_PORT; }
