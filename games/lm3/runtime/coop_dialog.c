/* The game's co-op dialog asks for the second controller: with one, its text says so and its Co-op plate does nothing. On the
 * Switch the system's own screen asked, after the dialog. Included by game_shim_eh.c after settings_pages.c (its texts). */
enum { DIALOG_TEXT = 352, DIALOG_TEXT2 = 424, DIALOG_STATE = 1112, DIALOG_YES = 1564, COOP_PLAYERS = 2 };
#define TEXT_OF_COOP 0xA64BCC38u                        /* "A mode where two players work together ..." */
static struct { uint64_t dialog; int asks; } g_coop;    /* the co-op dialog while it is open; asks: its text is the port's */

void f_71000a38a0(Ctx *c); void f_71000a19c0(Ctx *c); void f_71000a1df0(Ctx *c);
static void coop_text(Ctx *c) {
    int asks = game_port_pages->controllers() < COOP_PLAYERS;
    for (int at_ = DIALOG_TEXT; at_ <= DIALOG_TEXT2; at_ += DIALOG_TEXT2 - DIALOG_TEXT) {
        uint64_t text = g_coop.dialog + (uint64_t)at_;
        if (rd_u(text) > 8) continue;
        if (asks) say(c, text, TEXT_COOP, "Connect a second controller[p]to play Co-op.");
        else if (g_coop.asks) { c->x[0] = text; c->x[1] = TEXT_OF_COOP; f_71008041b0(c); }
    }
    g_coop.asks = asks;
}
void h_coop_open(Ctx *c) {
    uint64_t dialog = c->x[0];
    f_71000a38a0(c);
    if (!game_port_pages) return;
    g_coop.dialog = dialog;
    g_coop.asks = 0;
    coop_text(c);
}
void h_dialog_run(Ctx *c) {
    uint64_t dialog = c->x[0];
    f_71000a19c0(c);
    if (dialog != g_coop.dialog) return;
    if (rd_u(dialog + DIALOG_STATE)) coop_text(c); else g_coop.dialog = 0;
}
void h_dialog_event(Ctx *c) {                           /* as h_list_event */
    if (c->x[0] == g_coop.dialog && (uint32_t)c->x[3] == PRESSED && (uint32_t)c->x[2] == rd_u(g_coop.dialog + DIALOG_YES)) {
        if (game_port_pages->controllers() < COOP_PLAYERS) return;
        game_port_pages->players_stay();
    }
    f_71000a1df0(c);
}
