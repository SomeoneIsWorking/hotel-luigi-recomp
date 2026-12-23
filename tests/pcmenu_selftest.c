/* Self-test of runtime/pcmenu.c without the game: graphics.ini rewritten in place (gfx_option_set, gfx_ini_get), the options of the
 * Settings pages (pcmenu_rows.h), the pads after a covering screen, the overlay and the note.
 *   clang -D_GNU_SOURCE -D'__declspec(x)=' -Iruntime/posix -Iruntime -Iruntime/gen tests/pcmenu_selftest.c runtime/gfx_options.c \
 *         runtime/plat_posix.c -lm -o <folder>/pcmenu_selftest && <folder>/pcmenu_selftest <folder> */
#include "../runtime/pcmenu.c"
#include <assert.h>
#include <sys/stat.h>

volatile LONG g_guest_frozen;
static int g_win_applied, g_quit_called;
int nnhid_menu_key(int vk) { (void)vk; return 0; }
int nvn_front_post_pcmenu(void) { return 1; }
int display_window_apply(void) { g_win_applied++; return 1; }
void display_quit(void) { g_quit_called++; }
static int g_online_changed;
void mp_options_changed(void) { g_online_changed++; }
void display_frame_rate_apply(void) {}
void lm3_frame_rate_apply(void) {}
float rs_display_scale(void) { return 2.0f; }
unsigned nvn_vk_gpu_vendor(void) { return 0x1002; }
void display_mouse_want(int on) { (void)on; }
/* Witch Time issue 338: the keyboard's bindings, as nnpad_sdl.c keeps them (first | second << 8) */
#define TKB2(a, b) ((a) | ((b) << 8))
static const int g_tkb_def[25] = {TKB2(VK_RBUTTON, VK_RETURN), TKB2(VK_SPACE, VK_BACK), VK_LBUTTON, 'E', 'C', TKB2(VK_MBUTTON, 'V'),
    'R', 'F', TKB2('Q', VK_XBUTTON1), VK_SHIFT, VK_ESCAPE, VK_TAB, TKB2(VK_LEFT, '1'), TKB2(VK_UP, '2'), TKB2(VK_RIGHT, '3'), TKB2(VK_DOWN, 'T'),
    'A', 'W', 'D', 'S', 'J', 'I', 'L', 'K', VK_LCONTROL};
static int g_tkb[25], g_mcam = 1, g_minv, g_any_vk;
static float g_msens = 1.0f;
int nnpad_mouse_cfg(float *s, int *i) { *s = g_msens; *i = g_minv; return g_mcam; }
int nnpad_mouse_sens_set(const char *v) { g_msens = (float)atof(v); return 1; }
int nnpad_kb_vk(int idx) { return g_tkb[idx]; }
int nnpad_kb_set(int idx, int vk) { g_tkb[idx] = vk; return 1; }
int nnpad_kb_reset(void) { memcpy(g_tkb, g_tkb_def, sizeof g_tkb); g_mcam = 1; g_msens = 1.0f; g_minv = 0; return 1; }
int nnhid_menu_any_vk(void) { return g_any_vk; }
int display_mouse_wheel_take(void) { return 0; }
static const char *g_deadzone = "0.10";
const char *nnpad_deadzone_setting(void) { return g_deadzone; }
int nnpad_deadzone_set(const char *val) { g_deadzone = val; return 1; }
static const char *g_inv_cam_x = "off", *g_inv_cam_y = "off";
const char *nnpad_invert_camera_x_setting(void) { return g_inv_cam_x; }
int nnpad_invert_camera_x_set(const char *val) { g_inv_cam_x = val; return 1; }
const char *nnpad_invert_camera_y_setting(void) { return g_inv_cam_y; }
int nnpad_invert_camera_y_set(const char *val) { g_inv_cam_y = val; return 1; }
int nnpad_button_prompts(void) { return 3; }
int nnpad_prompts_by_letter(void) { return 1; }
static int g_bind_on;
static unsigned char g_bind_buf[16];
int nnpad_bind_get(unsigned char *out) { if (!g_bind_on) return 0; if (out) memcpy(out, g_bind_buf, 16); return 1; }
int nnpad_bind_set(const unsigned char *b) { if (!b) { g_bind_on = 0; return 1; } memcpy(g_bind_buf, b, 16); g_bind_on = 1; return 1; }
int display_mouse_pixels(int *x, int *y) { *x = *y = -1; return 0; }
SHORT GetAsyncKeyState(int vk) { (void)vk; return 0; }

void shaders_screen_paint(uint8_t *px, int w, int h, int percent, int seconds) { (void)seconds; memset(px, percent, (size_t)w * h * 4); }
void shaders_screen_end(void) {}
static char *slurp(const char *path) { FILE *f = fopen(path, "rb"); static char b[65536]; size_t n = fread(b, 1, sizeof b - 1, f); fclose(f); b[n] = 0; return strdup(b); }
static void spit(const char *path, const char *s) { FILE *f = fopen(path, "wb"); fputs(s, f); fclose(f); }
static void step(int i, int dir) { pcmenu_row_set(i, pcmenu_row_next(i, dir)); }

int main(int argc, char **argv) {
    memcpy(g_tkb, g_tkb_def, sizeof g_tkb);
    const char *dir = argc > 1 ? argv[1] : ".";
    char ini[300], buf[64], *s;
    snprintf(ini, sizeof ini, "%s/graphics_test.ini", dir);
    mkdir(dir, 0755);
    /* a file of CRLF lines with comments, an unknown key, a key twice, no newline at the end */
    spit(ini, "; comment = not a key\r\nwindow = windowed\r\nvsync   =   auto   \r\nmystery = 7\r\naspect_ratio = 21:9\r\nhud_area = 16:9\r\nhud = off\r\n[section]\r\nvsync = clock\r\nresolution_scale = 1.0");
    setenv("HL_GRAPHICS_CONFIG", ini, 1);
    assert(gfx_options()->present == 0);                   /* the last vsync line wins: clock */
    assert(gfx_ini_get("vsync", buf, sizeof buf) && !strcmp(buf, "clock"));
    assert(fabsf(gfx_options()->aspect_ratio - 21.0f / 9.0f) < 1e-5f && fabs(atof(getenv("RECOMPS_ASPECT")) - 21.0 / 9.0) < 1e-5);      /* <w>:<h>, handed on */
    assert(gfx_options()->hud_centre == 1 && !strcmp(getenv("RECOMPS_HUD_CENTRE"), "1"));
    assert(gfx_options()->hide_hud == 1);                  /* #118: hud = off, not taken for hud_area */
    {   /* the windowed size: the picture's shape at the file's height, made smaller to fit the screen */
        int w, h;
        gfx_window_size(0, 0, &w, &h); assert(w == gfx_options()->height * 21 / 9 && h == gfx_options()->height);
        gfx_window_size(h, h, &w, &h); assert(w == gfx_options()->height && h == (gfx_options()->height * 9 + 10) / 21);
    }
    assert(!gfx_ini_get("aspect", buf, sizeof buf));
    assert(gfx_option_set("vsync", "off") && gfx_options()->present == 2);
    s = slurp(ini);
    assert(!strcmp(s, "; comment = not a key\r\nwindow = windowed\r\nvsync   =   off   \r\nmystery = 7\r\naspect_ratio = 21:9\r\nhud_area = 16:9\r\nhud = off\r\n[section]\r\nvsync = off\r\nresolution_scale = 1.0"));
    free(s);
    assert(gfx_option_set("aspect", "stretch") && gfx_options()->aspect_stretch == 1);
    s = slurp(ini);
    assert(strstr(s, "resolution_scale = 1.0\r\naspect = stretch\r\n") && strstr(s, "mystery = 7\r\n"));
    free(s);
    assert(gfx_option_set("resolution_scale", "2.4") && gfx_options()->scale == 2.4f);
    assert(gfx_option_set("hdr", "on") && gfx_options()->hdr == 2);      /* the HDR keys apply live (Storybook #5) */
    assert(gfx_option_set("hdr_format", "scrgb") && gfx_options()->hdr_scrgb == 1);
    assert(gfx_option_set("hdr_paper_white", "250") && gfx_options()->hdr_paper_white == 250.0f);
    assert(gfx_option_set("hdr_peak", "1500") && gfx_options()->hdr_peak == 1500.0f);
    assert(gfx_option_set("hdr_gamma", "srgb") && gfx_options()->hdr_srgb == 1);
    assert(gfx_option_set("hdr_format", "hdr10") && gfx_options()->hdr_scrgb == 0);
    assert(gfx_option_set("hdr_gamma", "2.2") && gfx_options()->hdr_srgb == 0);
    spit(ini, "window = windowed\nwidth = 1280\nheight = 720\nvsync = auto\nresolution_scale = 1.6\nanisotropic_filtering = 8\n");      /* LF file */
    assert(gfx_option_set("width", "1920") && gfx_option_set("height", "1080") && gfx_options()->width == 1920 && gfx_options()->height == 1080);
    s = slurp(ini);
    assert(!strcmp(s, "window = windowed\nwidth = 1920\nheight = 1080\nvsync = auto\nresolution_scale = 1.6\nanisotropic_filtering = 8\n"));
    free(s);
    /* the options from that file (its 1.6, LF), changed as the pages change them */
    int rs = pcmenu_row("resolution_scale"), win = pcmenu_row("window"), dz = pcmenu_row("deadzone"), ix = pcmenu_row("invert_camera_x");
    pcmenu_rows_open();
    assert(pcmenu_row("vsync") == -1 && !strcmp(pcmenu_row_name(rs), "1.6 \xC3\x97 (1728p)") && pcmenu_row_height(rs) == 1728);
    step(rs, 1); assert(pcmenu_row_at(rs) == 8 && gfx_options()->scale == 2.0f && !g_work);      /* counts when the pages close */
    pcmenu_rows_close(); assert(pcmenu_take_work() == 1);
    pcmenu_rows_open(); pcmenu_rows_close(); assert(!pcmenu_take_work());      /* unchanged: nothing to do */
    pcmenu_rows_open();
    g_cur[rs] = -1; snprintf(g_raw[rs], sizeof g_raw[rs], "1.4");             /* a value that is not in the list: the nearest one that way */
    assert(!strcmp(k_rows[rs].val[pcmenu_row_next(rs, 1)], "1.6") && !strcmp(k_rows[rs].val[pcmenu_row_next(rs, -1)], "1.2"));
    snprintf(g_raw[rs], sizeof g_raw[rs], "9");
    assert(pcmenu_row_next(rs, 1) == -1 && !strcmp(k_rows[rs].val[pcmenu_row_next(rs, -1)], "3.0"));
    g_cur[rs] = row_count(rs) - 1; assert(pcmenu_row_next(rs, 1) == -1);      /* the last: stops */
    g_locked[rs] = 1; assert(pcmenu_row_next(rs, -1) == -1); g_locked[rs] = 0;
    step(win, 1); assert(g_win_applied == 1 && gfx_ini_get("window", buf, sizeof buf) && !strcmp(buf, "borderless"));
    step(dz, 1); step(dz, 1); assert(!strcmp(g_deadzone, "0.20"));
    step(ix, 1); assert(!strcmp(g_inv_cam_x, "on") && pcmenu_row_next(ix, 1) == -1); step(ix, -1); assert(!strcmp(g_inv_cam_x, "off"));
    assert(gfx_option_set("volume", "150") && gfx_options()->volume == 1.5f && gfx_option_set("volume", "999") && gfx_options()->volume == 2.0f && gfx_option_set("volume", "100"));
    {   /* the buttons: two change places, the way round, the reset */
        int b0 = pcmenu_row("bind_strobulb");
        step(b0, 1); assert(g_bind_on && g_bind_buf[RB_A] == RB_B && g_bind_buf[RB_B] == RB_A && !strcmp(pcmenu_row_name(b0), "B"));
        pcmenu_row_press(pcmenu_row("bind_preset")); assert(!g_bind_on && pcmenu_row_at(b0) == RB_A);
        assert(pcmenu_row_next(b0, -1) == 15);
    }
    {   /* the keys (Witch Time issue 338): a row waits, not for what is still held; a key taken from another action changes places with it */
        int zr = pcmenu_row("kb_suction"), sens = pcmenu_row("mouse_sensitivity");
        g_any_vk = VK_RETURN; pcmenu_row_press(zr);
        assert(pcmenu_row_waits(zr) && pcmenu_gate(0, 0) == 1 && pcmenu_row_waits(zr));
        g_any_vk = 0; pcmenu_gate(0, 0); g_any_vk = VK_RBUTTON; assert(pcmenu_gate(0, 0) == 1 && !pcmenu_row_waits(zr));
        assert(g_tkb[RB_ZR] == VK_RBUTTON && g_tkb[RB_A] == TKB2(VK_SHIFT, VK_RETURN) && !strcmp(pcmenu_row_name(zr), "Mouse 2"));
        g_any_vk = 0; assert(pcmenu_gate(0, 0) == 0);
        kb_assign(0, VK_RETURN); assert(g_tkb[0] == TKB2(VK_RETURN, VK_SHIFT));      /* its own second key: the two change places */
        kb_assign(0, 'V'); assert(g_tkb[0] == TKB2('V', VK_SHIFT) && g_tkb[5] == TKB2(VK_MBUTTON, VK_RETURN));      /* another's second key */
        step(sens, 1); assert(fabsf(g_msens - 1.25f) < 0.01f);
        pcmenu_row_press(pcmenu_row("kb_reset")); assert(!memcmp(g_tkb, g_tkb_def, sizeof g_tkb) && fabsf(g_msens - 1.0f) < 0.01f);
        assert(fonts_init());
        for (int vk = 1; vk < 256; vk++) { char lb[24]; for (const char *c = kb_vk_label(vk, lb, sizeof lb); *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); } }
        int timer = pcmenu_row("scarescraper_timer"), online = pcmenu_row("multiplayer"), who = pcmenu_row("steam_lobby_privacy");
        step(timer, 1); assert(gfx_options()->ss_timer_off && !g_online_changed); step(timer, -1); assert(!gfx_options()->ss_timer_off);
        step(online, 1); assert(gfx_options()->multiplayer == 2 && g_online_changed == 1); step(online, -1); assert(gfx_options()->multiplayer == 1);
        step(who, 1); step(who, 1); assert(gfx_options()->steam_lobby_privacy == 2 && g_online_changed == 4);
        pcmenu_row_press(pcmenu_row("quit")); assert(g_quit_called == 1);
    }
    pcmenu_rows_close(); pcmenu_take_work();
    {   /* a covering screen holds the game; afterwards each player reads an idle pad until that player has let go */
        int w, h, r[4]; unsigned gen;
        g_release = 0;
        assert(pcmenu_gate(0, 0xc00) == 0);                /* Start + Select is the game's */
        assert(pcmenu_cover_begin() && !pcmenu_cover_begin() && g_guest_frozen && pcmenu_kind() == COVER && !pcmenu_cover_size(&w, &h));
        assert(!pcmenu_panel_size(64, 36, r, &gen) && pcmenu_cover_size(&w, &h) && w == 64 && h == 36);
        uint8_t *px = calloc(64 * 36, 4);
        pcmenu_cover_show(px, 64, 36, 1); assert(pcmenu_panel_size(64, 36, r, &gen) && r[2] == 64 && pcmenu_gate(0, 0) == 1);
        free(px);
        pcmenu_cover_end(); assert(!g_guest_frozen && !pcmenu_kind());
        assert(pcmenu_gate(1, 1u << 10) == 1 && pcmenu_gate(0, 0) == 0 && pcmenu_gate(1, 1u << 10) == 1);      /* player 1's release does not free player 2 */
        assert(pcmenu_gate(1, 0) == 0 && pcmenu_gate(1, 1u << 10) == 0 && pcmenu_gate(0, 1u << 0) == 0);
        pcmenu_prep_show(42, -1); assert(pcmenu_kind() == FIRST_START && pcmenu_panel_size(64, 36, r, &gen) && g_px[0] == 42);
        pcmenu_prep_hide(); assert(!pcmenu_kind());
    }
    /* a new version over a player's file: its comments and keys, the player's values and keys, the old file kept */
    char old[320], bak[330];
    snprintf(old, sizeof old, "%s/graphics_old.ini", dir); snprintf(bak, sizeof bak, "%s.bak", old);
    const char *player = "; my note\r\n;   The small \"PC SETTINGS  F1 L3 + R3\" note\r\nvsync = off\r\nVSYNC = on\r\nmystery = 7\r\nwindow=borderless\r\nanisotropic_filtering = 8";
    remove(old);
    assert(gfx_ini_refresh(old) == 0);                     /* no file: nothing to do */
    spit(old, player);
    assert(gfx_ini_refresh(old) == 1);
    s = slurp(old);
    assert(!strstr(s, "L3 + R3") && !strstr(s, "my note"));
    assert(strstr(s, "\r\nvsync = on\r\n") && strstr(s, "\r\nwindow = borderless\r\n") && strstr(s, "\r\nanisotropic_filtering = 8\r\n"));      /* the last line with a key won */
    assert(strstr(s, "\r\nhdr = auto\r\n") && strstr(s, "\r\n\r\nmystery = 7\r\n") && !strcmp(slurp(bak), player));
    assert(gfx_ini_refresh(old) == 0 && !strcmp(slurp(old), s));      /* once */
    spit(old, "; my note\r\n"); { FILE *f = fopen(old, "ab"); fputs(s, f); fclose(f); }
    assert(gfx_ini_refresh(old) == 0 && strstr(slurp(old), "my note"));      /* the player's comment stays while the defaults stand */
    s = slurp("config/graphics.ini");                      /* the shipped file: LF, and nothing to do at a new install's first start */
    assert(!strstr(s, "\r\n"));
    spit(old, s);
    assert(gfx_ini_refresh(old) == 0);
    { char *d = strstr(s, "\nvsync = auto\n") + 1; memmove(d, d + 13, strlen(d + 13) + 1); }      /* a key gone: LF stays */
    spit(old, s);
    assert(gfx_ini_refresh(old) == 1 && !strstr(slurp(old), "\r\n") && strstr(slurp(old), "\nvsync = auto\n"));
#ifdef __linux__
    {   /* #74: partial graphics.ini written by the launcher on Steam Deck must default missing console_mode to handheld, while explicit docked stays docked */
        const char *prev_sd = getenv("SteamDeck");
        char saved_sd[16] = {0};
        if (prev_sd) snprintf(saved_sd, sizeof saved_sd, "%s", prev_sd);
        setenv("SteamDeck", "1", 1);
        spit(old, "window = fullscreen\nframe_rate = 60\n");
        assert(gfx_ini_refresh(old) == 1 && strstr(slurp(old), "\nconsole_mode = handheld\n") && strstr(slurp(old), "\nwindow = fullscreen\n"));
        spit(old, "window = fullscreen\nconsole_mode = docked\n");
        assert(gfx_ini_refresh(old) == 1 && strstr(slurp(old), "\nconsole_mode = docked\n"));
        if (prev_sd) setenv("SteamDeck", saved_sd, 1); else unsetenv("SteamDeck");
    }
#endif
    {   /* the performance overlay: shown while frame_time_overlay is on and nothing covers the game, at the top right, its words in the font's subset */
        int r[4], W = 1280, H = 720;
        unsigned gen;
        assert(!pcmenu_kind());
        pcmenu_perf(60, 16.67, 0);
        assert(!pcmenu_kind());                            /* off: nothing */
        assert(gfx_option_set("frame_time_overlay", "on") && gfx_options()->overlay && pcmenu_kind() == OVERLAY);
        assert(pcmenu_panel_size(W, H, r, &gen) && r[0] > W / 2 && r[0] + r[2] <= W && r[1] >= 0 && r[3] < 60);
        for (const char *c = g_perf; *c; c++) assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_head, *c));
        int lit = 0;
        for (int i = 0; i < g_pw * g_ph; i++) lit += g_px[i * 4 + 2] > 200;      /* yellow letters on the dark box */
        assert(lit > 50 && !strcmp(g_perf, "60 fps  16.7 ms"));
        assert(gfx_option_set("frame_time_overlay", "off") && !pcmenu_kind());
    }
    {   /* issue 189: the note (what F6 switched ray tracing to): shown without the overlay, beside it with it, gone when its time is over; every mode's words in the font's subset */
        int r[4], W = 1280, H = 720, w0;
        unsigned gen;
        static const char *const k_modes[] = {"ray tracing: path tracing", "ray tracing: occlusion shadows bounce light reflections", "ray tracing: OFF"};
        for (int m = 0; m < 3; m++) for (const char *c = k_modes[m]; *c; c++) assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_head, *c));
        assert(stbtt_FindGlyphIndex(&g_f_head, '|'));
        pcmenu_note(k_modes[2]);
        assert(pcmenu_kind() == OVERLAY && pcmenu_panel_size(W, H, r, &gen) && r[0] > W / 2 && r[0] + r[2] <= W);
        w0 = r[2];
        assert(gfx_option_set("frame_time_overlay", "on") && pcmenu_panel_size(W, H, r, &gen) && r[2] > w0);      /* "60 fps  16.7 ms  |  ray tracing: OFF" */
        pcmenu_note(k_modes[1]);                           /* the longest one still fits the picture */
        assert(pcmenu_panel_size(W, H, r, &gen) && r[0] >= 0 && r[0] + r[2] <= W);
        g_note_until = 0;                                  /* its time is over: the overlay alone, drawn again */
        assert(pcmenu_kind() == OVERLAY && pcmenu_panel_size(W, H, r, &gen) && r[2] < w0);
        assert(gfx_option_set("frame_time_overlay", "off") && !pcmenu_kind());
    }
    printf("pcmenu self-test: all checks passed\n");
    return 0;
}
