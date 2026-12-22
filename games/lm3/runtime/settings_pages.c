/* The port's pages in the game's Settings. The Settings list has a third row, the switch of E. Gadd's hints once he gives
 * them; here it is always there and opens the page of Controls with the port's rows in place of the game's: the pad's
 * picture away, the texts the port's, LB and RB going from page to page as they go between Luigi and Gooigi.
 * Included by game_shim_eh.c. How the game's menus work: docs/game-menus.md of the port's own repository. */
#include <string.h>
#include "port_pages.h"

__declspec(dllexport) const PortPages *volatile game_port_pages;      /* port_pages.c */
/* the hints of E. Gadd, whose row the port takes: 0 not given yet, 1 off, 2 on; port_pages.c shows and turns them */
__declspec(dllexport) volatile int game_hints;
__declspec(dllexport) volatile int game_hints_turn;

enum {
    /* the page */
    PAGE_LAYOUTS = 368, PAGE_TAB_L = 440, PAGE_TAB_R = 512, PAGE_TITLE = 800, LAYOUT_BYTES = 0x8b8,
    ROW_BYTES = 856, ROW_PART = 9792, ROW_HASH = 9804, ROW_LABEL = 0x2680, ROW_LABEL2 = 0x26c8, ROW_VALUE = 0x2710, ROW_LESS = 0x2758, ROW_MORE = 0x27a0,
    PAGE_ROW = 12184, PAGE_LAYOUT = 12192,
    /* the list */
    LIST_ROW = 3400, LIST_NEXT = 3404, LIST_HINTS_OFF = 3104, LIST_OPEN_PAGE = 3616, PLATE_BYTES = 1000, PLATE_HASH = 588, PLATE_LABEL = 640, PLATE_LABEL2 = 712,
    PLATE_VALUE = 928, PLATE_LESS = 1000, PLATE_MORE = 1072, PORT_PLATE = 2,
    /* names of animations */
    ARROW_OFF = 0x1595a, ARROW_ON = 0xa7c, TAB_ON = 0x0f193b68,
    /* buttons */
    KEY_BACK = 0x1c, KEY_L = 0x23, KEY_R = 0x24,
    VISIBLE = 0x40, KIND = 15, KIND_SCENE = 7, SHARED = 3, PRESSED = 4,
};
#define SAVE     0x71019d0940ULL                        /* the player's profile */
#define SAVE_HINTS_GIVEN 0x3893
#define INPUT    0x7101c90178ULL
#define FOCUS    0x71019d0790ULL
static const float ROW_Y[PORT_ROWS] = {40, -50, -140};   /* the rows, with no pad above them */
#define RULE_BELOW 42.f                                 /* the line under a row */

enum { TEXT_TITLE = 2 * PORT_ROWS, TEXT_ENTRY, TEXT_OPEN, TEXTS, MOVED = 16, SAID = 64 };      /* before them the rows' labels and values */
static struct {
    int asked, on, page;                                /* asked: what the list opens next; on: the page shows the port's rows */
    uint64_t list;
    uint64_t hidden[64]; int nhidden;
    struct { uint64_t data; float y; } moved[MOVED]; int nmoved;
    struct { uint64_t part, data, string; uint32_t name; uint8_t kind; } said[SAID]; int nsaid;      /* the page's texts before the port's */
    uint16_t text[TEXTS][PORT_TEXT]; uint32_t text_id[TEXTS];
} g_pp;

static uint64_t rd_(uint64_t a) { return *(const uint64_t *)(uintptr_t)a; }
static uint32_t rd_u(uint64_t a) { return *(const uint32_t *)(uintptr_t)a; }
static uint8_t *at(uint64_t a) { return (uint8_t *)(uintptr_t)a; }

void f_7100803c20(Ctx *c); void f_71008041b0(Ctx *c); void f_71007f7cf0(Ctx *c); void f_71007fc2f0(Ctx *c); void f_71007ffd00(Ctx *c);
static void slot(Ctx *c, uint64_t obj, int offset) { c->x[0] = obj; call_indirect(c, rd_(rd_(obj) + (uint64_t)offset)); }
static int key_down(Ctx *c, int key) { c->x[0] = rd_(INPUT); c->x[1] = 0; c->x[2] = (uint64_t)key; f_71007ffd00(c); return c->x[0] & 1; }

/* ---- parts: a handle is a count and a list of parts, 16 bytes each */
#define EACH(part, handle) for (uint64_t e_ = rd_((handle) + 8), end_ = e_ ? e_ + rd_u(handle) * 16ULL : 0, part; e_ < end_ && ((part = rd_(e_)), 1); e_ += 16)
static void touch(uint64_t part, int what) {            /* what: 1 the place, 0x20 shown or hidden */
    uint64_t node = rd_(part + 8);
    if (!node) return;
    *(uint16_t *)(uintptr_t)(node + 24) |= (uint16_t)what;
    for (; node; node = rd_(node + 16)) *at(node + 28) |= 0x80;
}
static void show(uint64_t part, int on) {
    if (!(*at(part) & VISIBLE) == !on) return;
    *at(part) ^= VISIBLE;
    touch(part, 0x20);
}
static void show_all(uint64_t handle, int on) { EACH(p, handle) show(p, on); }
static void animate(Ctx *c, uint64_t handle, int name) {
    EACH(p, handle) { c->x[0] = p; c->x[1] = (uint32_t)name; c->x[2] = c->x[3] = 1; f_71007f7cf0(c); }
}
static void hide_kept(uint64_t part) {
    if (!(*at(part) & VISIBLE) || g_pp.nhidden >= 64) return;
    show(part, 0);
    g_pp.hidden[g_pp.nhidden++] = part;
}
static uint64_t first_child(uint64_t part) {
    if (at(part)[2]) return part + 24ULL * at(part)[2];
    uint64_t node = rd_(part + 8), scene = (*at(part) & KIND) == KIND_SCENE && node ? rd_(node + 8) : 0;
    return scene && *at(scene) ? rd_(scene + 40) : 0;
}
static uint64_t next_part(uint64_t part) { return at(part)[3] ? part + 24ULL * at(part)[3] : 0; }
static int is_in(uint64_t part, uint64_t handle) { EACH(p, handle) if (p == part) return 1; return 0; }
/* hides all of the pad's scene but the title and the tabs: the pad's picture beside the tabs, its lines beside the title */
static int only_title(uint64_t page, uint64_t first, uint64_t title) {
    for (uint64_t p = first; p; p = next_part(p)) {
        uint64_t kid = first_child(p);
        if (!is_in(p, title) && !(kid && only_title(page, kid, title))) continue;
        for (uint64_t q = first; q; q = next_part(q)) if (q != p && !is_in(q, page + PAGE_TAB_L) && !is_in(q, page + PAGE_TAB_R)) hide_kept(q);
        return 1;
    }
    return 0;
}

/* ---- texts */
static int widen(uint16_t *out, int cap, const char *s) {      /* UTF-8, its first 0x800 letters; 1: changed */
    uint16_t w[PORT_TEXT];
    int n = 0;
    for (const uint8_t *p = (const uint8_t *)s; *p && n < cap - 1 && n < PORT_TEXT - 1; p++) w[n++] = *p >= 0xC0 && p[1] ? (uint16_t)((*p & 31) << 6 | (p[1] & 63)) : *p, p += *p >= 0xC0 && p[1];
    w[n] = 0;
    if (!memcmp(w, out, (size_t)(n + 1) * 2)) return 0;
    memcpy(out, w, (size_t)(n + 1) * 2);
    return 1;
}
/* A part has a text in each of its keys, chosen and not; a part being loaded reads its key again. 0: no room to keep it */
static int said_kept(uint64_t part) {
    uint64_t d = rd_(part + 16);
    for (int k = 0; k < g_pp.nsaid; k++) if (g_pp.said[k].data == d) return 1;
    if (g_pp.nsaid == SAID) return 0;
    g_pp.said[g_pp.nsaid].part = part;
    g_pp.said[g_pp.nsaid].data = d;
    g_pp.said[g_pp.nsaid].string = rd_(d + 88);
    g_pp.said[g_pp.nsaid].name = rd_u(d + 156);
    g_pp.said[g_pp.nsaid++].kind = *at(d + 160);
    return 1;
}
static void said_again(void) {
    while (g_pp.nsaid) {
        uint64_t part = g_pp.said[--g_pp.nsaid].part, d = g_pp.said[g_pp.nsaid].data, string = g_pp.said[g_pp.nsaid].string;
        *(uint64_t *)(uintptr_t)(d + 88) = string;
        *(uint32_t *)(uintptr_t)(d + 156) = g_pp.said[g_pp.nsaid].name;
        *at(d + 160) = g_pp.said[g_pp.nsaid].kind;
        if (*at(d + 160) != SHARED || rd_(part + 16) != d || !rd_(part + 8)) continue;
        *(uint64_t *)(uintptr_t)(d + 96) = rd_(string + 16);      /* a part on the screen is one of its string's readers */
        *(uint64_t *)(uintptr_t)(string + 16) = part;
    }
}
static void say(Ctx *c, uint64_t handle, int k, const char *s) {
    if (widen(g_pp.text[k], PORT_TEXT, s) || !g_pp.text_id[k]) g_pp.text_id[k] = 0xFFFE0000u | (uint32_t)k << 8 | ((g_pp.text_id[k] + 1) & 255);
    int stale = 0;
    EACH(p, handle) { uint64_t d = rd_(p + 16); stale |= *at(d + 160) != 1 || rd_u(d + 156) != g_pp.text_id[k] || rd_(d + 88) != (uint64_t)(uintptr_t)g_pp.text[k]; }
    if (!stale) return;
    if (k < TEXT_ENTRY) EACH(o, handle) if (!said_kept(o)) return;
    c->x[0] = handle; c->x[1] = g_pp.text_id[k];
    f_71008041b0(c);              /* no text of the game has this name: the parts take the string below */
    EACH(q, handle) *(uint64_t *)(uintptr_t)(rd_(q + 16) + 88) = (uint64_t)(uintptr_t)g_pp.text[k];
}

/* ---- the page */
static void place(uint64_t part, float y) {            /* in the part's key, which the opening's animation writes again */
    uint64_t d = rd_(part + 16), node = rd_(part + 8);
    float *py = (float *)(uintptr_t)(d + 20);
    if (*py != y) {
        int k = 0;
        while (k < g_pp.nmoved && g_pp.moved[k].data != d) k++;
        if (k == MOVED) return;
        if (k == g_pp.nmoved) { g_pp.moved[k].data = d; g_pp.moved[k].y = *py; g_pp.nmoved++; }
        *py = y;
        touch(part, 1);
    } else if (node && *(const float *)(uintptr_t)(node + 172) != y) touch(part, 1);
}
/* the lines under the rows follow the first row in the scene, the last row's first */
static uint64_t rule_of(uint64_t page, int n) {
    uint64_t p = next_part(rd_(page + ROW_PART));
    for (int k = PORT_ROWS - 1; p && k > n; k--) p = next_part(p);
    return p;
}
static int row_count(void) { PortRow r; int n = 0; while (n < PORT_ROWS && game_port_pages->row(g_pp.page, n, &r)) n++; return n; }
static void tab(Ctx *c, uint64_t handle, int on) {      /* a tab's button; the lights beside it are the game's players */
    show_all(handle, on);
    animate(c, handle, TAB_ON);
    EACH(t, handle) for (uint64_t p = first_child(t); p; p = next_part(p)) if ((*at(p) & KIND) == KIND_SCENE) hide_kept(p);
}
static void page_show(Ctx *c, uint64_t page) {
    const PortPages *pp = game_port_pages;
    uint64_t title = page + (uint64_t)rd_u(page + PAGE_LAYOUT) * LAYOUT_BYTES + PAGE_TITLE;
    uint32_t chosen = rd_u(page + PAGE_ROW);
    EACH(l, page + PAGE_LAYOUTS) { uint64_t kid = first_child(l); if (kid && only_title(page, kid, title)) break; }
    say(c, title, TEXT_TITLE, pp->name(g_pp.page));
    tab(c, page + PAGE_TAB_L, g_pp.page > 0);
    tab(c, page + PAGE_TAB_R, g_pp.page < pp->count - 1);
    for (int n = 0; n < PORT_ROWS; n++) {
        PortRow r;
        uint64_t row = page + (uint64_t)n * ROW_BYTES, part = rd_(row + ROW_PART);
        int has = pp->row(g_pp.page, n, &r);
        uint64_t rule = rule_of(page, n);
        show(part, has);
        place(part, ROW_Y[n]);
        if (rule) { show(rule, has); place(rule, ROW_Y[n] - RULE_BELOW); }
        if (!has) continue;
        say(c, row + ROW_LABEL, n, r.label);
        if (rd_u(row + ROW_LABEL2) <= 8) say(c, row + ROW_LABEL2, n, r.label);
        say(c, row + ROW_VALUE, PORT_ROWS + n, r.value);
        animate(c, row + ROW_LESS, r.less && chosen == (uint32_t)n ? ARROW_ON : ARROW_OFF);
        animate(c, row + ROW_MORE, r.more && chosen == (uint32_t)n ? ARROW_ON : ARROW_OFF);
    }
}
static void page_game_again(uint64_t page) {      /* as the game left it: the parts' keys stay in memory for the next page */
    while (g_pp.nhidden) show(g_pp.hidden[--g_pp.nhidden], 1);
    while (g_pp.nmoved) { g_pp.nmoved--; *(float *)(uintptr_t)(g_pp.moved[g_pp.nmoved].data + 20) = g_pp.moved[g_pp.nmoved].y; }
    show_all(page + PAGE_TAB_L, 0);                     /* the game shows them again when Gooigi is there */
    show_all(page + PAGE_TAB_R, 0);
    for (int n = 0; n < PORT_ROWS; n++) {
        uint64_t row = page + (uint64_t)n * ROW_BYTES, part = rd_(row + ROW_PART);
        uint64_t rule = rule_of(page, n);
        show(part, 1);
        touch(part, 1);
        if (rule) { show(rule, 1); touch(rule, 1); }
    }
    said_again();
}

void f_71000a4a20(Ctx *c); void f_71000a49d0(Ctx *c); void f_71000a4be0(Ctx *c); void f_71000a4ef0(Ctx *c); void f_71000a5480(Ctx *c);
void h_page_enter(Ctx *c) {
    uint64_t page = c->x[0];
    f_71000a4a20(c);                                    /* the game's rows first: it finds which pad's picture is on the page */
    if (!g_pp.asked || !game_port_pages) return;
    g_pp.on = 1;
    g_pp.page = 0;
    game_port_pages->opened();
    page_show(c, page);
}
void h_page_closed(Ctx *c) {
    uint64_t page = c->x[0];
    if (g_pp.on) {
        g_pp.on = 0;
        page_game_again(page);
        game_port_pages->closed();
        c->x[0] = page;
    }
    f_71000a49d0(c);
}
/* the switch of the hints is the list's own: it asks to keep the change when the list closes */
static void hints_turn(void) {
    uint8_t *off = at(g_pp.list + LIST_HINTS_OFF);
    if (game_hints_turn) *off = game_hints_turn == 1;
    game_hints_turn = 0;
    game_hints = !*at(rd_(SAVE) + SAVE_HINTS_GIVEN) ? 0 : *off ? 1 : 2;
}
void h_page_refresh(Ctx *c) { if (g_pp.on) { hints_turn(); page_show(c, c->x[0]); } else f_71000a5480(c); }
void h_page_run(Ctx *c) {
    uint64_t page = c->x[0];
    if (g_pp.on && !key_down(c, KEY_BACK)) {
        int dir = key_down(c, KEY_R) - key_down(c, KEY_L), to = g_pp.page + dir;
        if (dir && to >= 0 && to < game_port_pages->count) {
            g_pp.page = to;
            *(uint32_t *)(uintptr_t)(page + PAGE_ROW) = 0;
            slot(c, page, 320);                         /* the sound of a turned page */
            c->x[0] = rd_(rd_(FOCUS) + 16); c->x[1] = 0xFFFFFFFFu; f_71007fc2f0(c);      /* the first row is chosen */
        }
        hints_turn();
        page_show(c, page);
        return;
    }
    c->x[0] = page;
    f_71000a4be0(c);
}
void h_page_move(Ctx *c) {                              /* x2: 0 left, 1 right, 2 up, 3 down; answers the chosen row's name */
    if (!g_pp.on) { f_71000a4ef0(c); return; }
    uint64_t page = c->x[0], way = c->x[2] & 0xFFFFFFFFu;
    int n = (int)rd_u(page + PAGE_ROW), rows = row_count();
    PortRow r;
    if (way < 2) {
        if (game_port_pages->row(g_pp.page, n, &r) && (way ? r.more : r.less)) { game_port_pages->step(g_pp.page, n, way ? 1 : -1); slot(c, page, 312); }
    } else if (way < 4) {
        int to = n + (way == 3 ? 1 : -1);
        if (to >= 0 && to < rows) { *(uint32_t *)(uintptr_t)(page + PAGE_ROW) = (uint32_t)(n = to); slot(c, page, 304); }
    }
    c->x[0] = rd_u(page + (uint64_t)n * ROW_BYTES + ROW_HASH);
}

void f_71000a5160(Ctx *c);
void h_page_event(Ctx *c) {                             /* as h_list_event */
    uint64_t page = c->x[0];
    int pressed = g_pp.on && (uint32_t)c->x[3] == PRESSED;
    f_71000a5160(c);
    if (!pressed) return;
    game_port_pages->press(g_pp.page, (int)rd_u(page + PAGE_ROW));
    slot(c, page, 312);
}

/* ---- the list: its third plate is a row with a value, not a button */
static void list_row(Ctx *c, uint64_t list) {
    if (!game_port_pages) return;
    uint64_t row = list + (uint64_t)PORT_PLATE * PLATE_BYTES;
    say(c, row + PLATE_LABEL, TEXT_ENTRY, game_port_pages->entry);
    if (rd_u(row + PLATE_LABEL2) <= 8) say(c, row + PLATE_LABEL2, TEXT_ENTRY, game_port_pages->entry);      /* the red look's second layer */
    say(c, row + PLATE_VALUE, TEXT_OPEN, "Open");
    animate(c, row + PLATE_LESS, ARROW_OFF);
    animate(c, row + PLATE_MORE, rd_u(list + LIST_ROW) == PORT_PLATE ? ARROW_ON : ARROW_OFF);
}
void f_71001629e0(Ctx *c); void f_7100161ab0(Ctx *c); void f_7100161be0(Ctx *c);
void h_list_open(Ctx *c) {
    uint64_t list = c->x[0];
    g_pp.asked = 0;
    g_pp.list = list;
    f_71001629e0(c);
    list_row(c, list);
}
/* the list's states, each frame: the game writes its hints' On or Off into the row */
#define LIST_RUN(name, run) void f_##run(Ctx *c); void h_list_run_##name(Ctx *c) { uint64_t list = c->x[0]; f_##run(c); list_row(c, list); }
LIST_RUN(opening, 7100161630)
LIST_RUN(open, 7100161820)
LIST_RUN(away_a, 7100161f50)
LIST_RUN(away_b, 7100162150)
LIST_RUN(closing, 71001623d0)
void h_list_move(Ctx *c) {
    uint64_t list = c->x[0];
    if (game_port_pages && rd_u(list + LIST_ROW) == PORT_PLATE && (c->x[2] & 0xFFFFFFFFu) < 2) { c->x[0] = rd_u(list + (uint64_t)PORT_PLATE * PLATE_BYTES + PLATE_HASH); return; }
    f_7100161ab0(c);
}
static void to_state(Ctx *c, uint64_t obj, uint64_t next) {      /* as the game does it: leave the old state, enter the new one */
    uint64_t was = rd_(obj + 240);
    if (was == next) return;
    *(uint64_t *)(uintptr_t)(obj + 248) = obj;
    if (was && rd_(was) != rd_(next) && rd_(was + 16)) { c->x[0] = obj; call_indirect(c, rd_(was + 16)); }
    *(uint64_t *)(uintptr_t)(obj + 240) = next;
    if (rd_(next)) { c->x[0] = obj; call_indirect(c, rd_(next)); }
}
void h_list_event(Ctx *c) {                             /* x2: the plate's name, x3: what happened to it, 4 = pressed */
    uint64_t list = c->x[0];
    uint32_t plate = (uint32_t)c->x[2], what = (uint32_t)c->x[3];
    if (what == PRESSED) g_pp.asked = game_port_pages && plate == rd_u(list + (uint64_t)PORT_PLATE * PLATE_BYTES + PLATE_HASH);
    if (what != PRESSED || !g_pp.asked) { f_7100161be0(c); return; }
    slot(c, list, 360);                                 /* the sound of a pressed plate */
    *(uint32_t *)(uintptr_t)(list + LIST_ROW) = PORT_PLATE;
    *(uint32_t *)(uintptr_t)(list + LIST_NEXT) = 2;
    to_state(c, list, list + LIST_OPEN_PAGE);
}
/* The four classes of the list say how its plates stand (1, 4: all three; 2, 3: without the third) and whether the third is missing */
#define LIST_CLASS(name, stands, two) \
    void f_##stands(Ctx *c); void f_##two(Ctx *c); \
    void h_list_stands_##name(Ctx *c) { f_##stands(c); uint32_t w = (uint32_t)c->x[0]; if (game_port_pages) c->x[0] = w == 2 ? 1 : w == 3 ? 4 : w; } \
    void h_list_two_##name(Ctx *c) { f_##two(c); if (game_port_pages) c->x[0] = 0; }
LIST_CLASS(a, 7100163870, 7100163e60)
LIST_CLASS(b, 7100164b90, 71001651c0)
LIST_CLASS(c, 71001660a0, 7100166a00)
LIST_CLASS(d, 7100167850, 7100167de0)
