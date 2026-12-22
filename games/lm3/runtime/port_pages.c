/* What the port's pages of the game's Settings hold (port_pages.h; shown by settings_pages.c in the game library).
 * Every row is an option of the PC menu (pcmenu_rows.h), but the hints of E. Gadd, which are the game's. */
#include <stdio.h>
#include <string.h>
#include "plat.h"
#include "gfx_options.h"
#include "pcmenu_rows.h"
#include "nnpad.h"
#include "port_pages.h"

int nnhid_controllers(void);                                /* nnhid.c */
__declspec(dllimport) extern const PortPages *volatile game_port_pages;
__declspec(dllimport) extern volatile int game_hints, game_hints_turn;

typedef enum { PLAIN, FULLSCREEN, HEIGHT, QUALITY, PERCENT, HINTS, PLAYER_1, PLAYER_2, BUTTON, KEY, DO } How;      /* how a row's value is said and changed */
typedef struct { const char *label, *key; How how; int (*shown)(void); } Item;
enum { PAGES = 7, ITEMS = 6, BUTTONS = 16, KEYS = 25, SURE_MS = 4000 };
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
    {"Controllers", {{"Player 1", NULL, PLAYER_1, NULL}, {"Player 2", NULL, PLAYER_2, NULL}}},
    {"Buttons", {{NULL, "bind_strobulb", BUTTON, on_pad}, {"All Buttons", "bind_preset", DO, on_pad},      /* a row for each action from the first on */
                 {NULL, "kb_strobulb", KEY, on_mouse}, {"All Keys", "kb_reset", DO, on_mouse}}},
    {"Game", {{"Health and Money", "hud", PLAIN, NULL}, {"Hints from E. Gadd", NULL, HINTS, hints_given}, {"Quit to Desktop", "quit", DO, NULL}}},
};

static int span(const Item *it) { return it->how == BUTTON ? BUTTONS : it->how == KEY ? KEYS : 1; }
/* the item of a row and, for one that stands for several options, which of them */
static const Item *item_of(int page, int row, int *nth) {
    for (const Item *it = PAGE[page].item; it < PAGE[page].item + ITEMS && (it->label || it->key); it++) {
        if (it->shown && !it->shown()) continue;
        if (row < span(it)) { *nth = row; return it; }
        row -= span(it);
    }
    return NULL;
}
static const char *page_name(int page) { return PAGE[page].item[0].key && !strcmp(PAGE[page].item[0].key, "bind_strobulb") && on_mouse() ? "Keys" : PAGE[page].name; }
static const Item *g_sure;                                  /* asked once; the next press does it */
static ULONGLONG g_sure_at;
static int sure(const Item *it) { return g_sure == it && GetTickCount64() - g_sure_at < SURE_MS; }
static int is_player(const Item *it) { return it->how == PLAYER_1 || it->how == PLAYER_2; }
static int page_row(int page, int row, PortRow *out) {
    int nth;
    const Item *it = item_of(page, row, &nth);
    if (!it) return 0;
    if (it->label) snprintf(out->label, sizeof out->label, "%s", it->label);
    else snprintf(out->label, sizeof out->label, "%s", pcmenu_row_label(pcmenu_row(it->key) + nth));
    if (it->how == HINTS) {
        snprintf(out->value, sizeof out->value, "%s", game_hints == 2 ? "On" : "Off");
        out->less = game_hints == 1;
        out->more = game_hints == 2;
        return 1;
    }
    if (is_player(it)) {
        int player = it->how - PLAYER_1;
        if (!nnpad_player_name(player, out->value, sizeof out->value)) snprintf(out->value, sizeof out->value, "%s", nnpad_keyboard_player() == player ? "Keyboard" : "None");
        out->less = nnpad_player_next(player, -1, 0);
        out->more = nnpad_player_next(player, 1, 0);
        return 1;
    }
    int i = pcmenu_row(it->key) + nth, at = pcmenu_row_at(i);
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
    int nth;
    const Item *it = item_of(page, row, &nth);
    if (it && it->how == KEY) pcmenu_row_press(pcmenu_row(it->key) + nth);
    else if (it && it->how == DO && sure(it)) { g_sure = NULL; pcmenu_row_press(pcmenu_row(it->key) + nth); }
    else if (it && it->how == DO) { g_sure = it; g_sure_at = GetTickCount64(); }
}
static void page_step(int page, int row, int dir) {
    int nth;
    const Item *it = item_of(page, row, &nth);
    if (!it) return;
    if (it->how == KEY || it->how == DO) { page_press(page, row); return; }
    if (is_player(it)) { nnpad_player_next(it->how - PLAYER_1, dir, 1); return; }
    if (it->how == HINTS) { game_hints_turn = dir > 0 ? 1 : 2; return; }
    int i = pcmenu_row(it->key) + nth, at = pcmenu_row_at(i);
    pcmenu_row_set(i, it->how == FULLSCREEN && at > 0 ? 0 : pcmenu_row_next(i, dir));
}
static const PortPages PAGES_OF_PORT = {"PC Settings", PAGES, page_name, page_row, page_step, page_press, pcmenu_rows_open, pcmenu_rows_close, nnhid_controllers};
void port_pages_ready(void) { game_port_pages = &PAGES_OF_PORT; }
