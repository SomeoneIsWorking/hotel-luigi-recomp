/* Self-test of the PC settings menu without the game: graphics.ini rewritten in place (gfx_option_set, gfx_ini_get) and the
 * panel drawn at two window sizes (pcmenu.c), the pictures written as BMP into the folder given (for a look).
 *   clang -D_GNU_SOURCE -D'__declspec(x)=' -Iruntime/posix -Iruntime -Iruntime/gen tests/pcmenu_selftest.c runtime/gfx_options.c \
 *         runtime/plat_posix.c -lm -o /tmp/pcmenu_selftest && /tmp/pcmenu_selftest /tmp/pcmenu_test */
#include "../runtime/pcmenu.c"
#include <assert.h>
#include <sys/stat.h>

volatile LONG g_guest_frozen, g_display_close;
static int g_vsync_applied, g_win_applied, g_quit_called;
void nnhid_menu_read(uint64_t *b, int *lx, int *ly) { *b = 0; *lx = *ly = 0; }
int nnhid_menu_key(int vk) { (void)vk; return 0; }
int nvn_front_post_pcmenu(void) { return 1; }
static int g_hdr_on;
int nvn_vk_hdr_on(void) { return g_hdr_on; }
void display_vsync_apply(void) { g_vsync_applied++; }
int display_window_apply(void) { g_win_applied++; return 1; }
void display_quit(void) { g_quit_called++; }
void display_mouse_want(int on) { (void)on; }
static char g_clip[128];
static int g_mp_inited_stub, g_mp_applied, g_mp_invited, g_mp_left;
static char g_mp_code_stub[32] = "HL-TEST1234";
int display_clipboard_set(const char *t) { snprintf(g_clip, sizeof g_clip, "%s", t ? t : ""); return 1; }
int display_clipboard_get(char *out, size_t cap) { snprintf(out, cap, "%s", g_clip); return g_clip[0] != 0; }
void mp_init(void) { g_mp_inited_stub++; }
void mp_apply_options(void) { g_mp_applied++; }
void mp_status_text(char *buf, size_t cap) { snprintf(buf, cap, "Steam ready (Tester)"); }
int  mp_lobby_code(char *buf, size_t cap) { snprintf(buf, cap, "%s", g_mp_code_stub); return g_mp_code_stub[0] != 0; }
int  mp_open_steam_invite(void) { g_mp_invited++; return 1; }
int  mp_join_by_code(const char *code, char *msg_out, size_t msg_cap) { snprintf(msg_out, msg_cap, "Queued %s", code); return 1; }
void mp_leave_lobby(void) { g_mp_left++; }
/* Witch Time issue 338: the keyboard's bindings, as nnpad_sdl.c keeps them (first | second << 8) */
#define TKB2(a, b) ((a) | ((b) << 8))
static const int g_tkb_def[25] = {TKB2(VK_RBUTTON, VK_RETURN), TKB2(VK_SPACE, VK_BACK), VK_LBUTTON, 'E', 'C', TKB2(VK_MBUTTON, 'V'),
    'R', 'F', TKB2('Q', VK_XBUTTON1), VK_SHIFT, VK_ESCAPE, VK_TAB, TKB2(VK_LEFT, '1'), TKB2(VK_UP, '2'), TKB2(VK_RIGHT, '3'), TKB2(VK_DOWN, 'T'),
    'A', 'W', 'D', 'S', 'J', 'I', 'L', 'K', VK_LCONTROL};
static int g_tkb[25], g_mcam = 1, g_minv, g_any_vk;
static float g_msens = 1.0f;
int nnpad_mouse_cfg(float *s, int *i) { *s = g_msens; *i = g_minv; return g_mcam; }
int nnpad_mouse_cam_set(const char *v) { g_mcam = !strcmp(v, "on"); return 1; }
int nnpad_mouse_sens_set(const char *v) { g_msens = (float)atof(v); return 1; }
int nnpad_mouse_inv_set(const char *v) { g_minv = !strcmp(v, "on"); return 1; }
int nnpad_kb_vk(int idx) { return g_tkb[idx]; }
int nnpad_kb_set(int idx, int vk) { g_tkb[idx] = vk; return 1; }
int nnpad_kb_reset(void) { memcpy(g_tkb, g_tkb_def, sizeof g_tkb); g_mcam = 1; g_msens = 1.0f; g_minv = 0; return 1; }
int nnhid_menu_any_vk(void) { return g_any_vk; }
int display_mouse_wheel_take(void) { return 0; }
static const char *g_prompts = "playstation";
const char *nnpad_prompts_setting(void) { return g_prompts; }
int nnpad_prompts_set(const char *val) { g_prompts = val; return 1; }
static const char *g_layout = "auto";
const char *nnpad_layout_setting(void) { return g_layout; }
int nnpad_layout_set(const char *val) { g_layout = val; return 1; }
static const char *g_deadzone = "0.10";
const char *nnpad_deadzone_setting(void) { return g_deadzone; }
int nnpad_deadzone_set(const char *val) { g_deadzone = val; return 1; }
static const char *g_inv_cam_x = "off", *g_inv_cam_y = "off", *g_hd_rumble = "on", *g_xbox_buttons = "plain";
const char *nnpad_invert_camera_x_setting(void) { return g_inv_cam_x; }
int nnpad_invert_camera_x_set(const char *val) { g_inv_cam_x = val; return 1; }
const char *nnpad_invert_camera_y_setting(void) { return g_inv_cam_y; }
int nnpad_invert_camera_y_set(const char *val) { g_inv_cam_y = val; return 1; }
const char *nnpad_hd_rumble_setting(void) { return g_hd_rumble; }
int nnpad_hd_rumble_set(const char *val) { g_hd_rumble = val; return 1; }
const char *nnpad_xbox_buttons_setting(void) { return g_xbox_buttons; }
int nnpad_xbox_buttons_set(const char *val) { g_xbox_buttons = val; return 1; }
int nnpad_button_prompts(void) { return 3; }
int nnpad_prompts_by_letter(void) { return 1; }
static int g_bind_on;
static unsigned char g_bind_buf[16];
int nnpad_bind_get(unsigned char *out) { if (!g_bind_on) return 0; if (out) memcpy(out, g_bind_buf, 16); return 1; }
int nnpad_bind_set(const unsigned char *b) { if (!b) { g_bind_on = 0; return 1; } memcpy(g_bind_buf, b, 16); g_bind_on = 1; return 1; }
static uint32_t g_pad;
static int row_of(const char *key) { for (int i = 0; i < NROW; i++) if (!strcmp(k_rows[i].key, key)) return i; return -1; }
uint32_t nnhid_menu_pad(void) { return g_pad; }
int display_mouse_pixels(int *x, int *y) { *x = *y = -1; return 0; }
SHORT GetAsyncKeyState(int vk) { (void)vk; return 0; }

static char *slurp(const char *path) { FILE *f = fopen(path, "rb"); static char b[65536]; size_t n = fread(b, 1, sizeof b - 1, f); fclose(f); b[n] = 0; return strdup(b); }
static void spit(const char *path, const char *s) { FILE *f = fopen(path, "wb"); fputs(s, f); fclose(f); }
static void save_bmp(const char *path, const uint8_t *px, int w, int h) {
    FILE *f = fopen(path, "wb");
    uint8_t head[54] = {'B', 'M'};
    uint32_t row = ((uint32_t)w * 3 + 3) & ~3u, size = 54 + row * (uint32_t)h, v;
    memcpy(head + 2, &size, 4); v = 54; memcpy(head + 10, &v, 4); v = 40; memcpy(head + 14, &v, 4); memcpy(head + 18, &w, 4); memcpy(head + 22, &h, 4); head[26] = 1; head[28] = 24;
    fwrite(head, 1, 54, f);
    uint8_t *r = calloc(1, row);
    for (int y = h - 1; y >= 0; y--) { for (int x = 0; x < w; x++) memcpy(r + x * 3, px + ((size_t)y * w + x) * 4, 3); fwrite(r, 1, row, f); }
    free(r); fclose(f);
}
static void panel(const char *dir, const char *name, int W, int H) {
    int r[4]; unsigned gen;
    assert(pcmenu_panel_size(W, H, r, &gen));
    assert(r[0] >= 0 && r[1] >= 0 && r[0] + r[2] <= W && r[1] + r[3] <= H && r[2] > 100 && r[3] > 100);
    uint8_t *px = malloc((size_t)r[2] * r[3] * 4);
    pcmenu_panel_read(px, r[2], r[3]);
    char path[300]; snprintf(path, sizeof path, "%s/%s.bmp", dir, name);
    save_bmp(path, px, r[2], r[3]);
    printf("panel %dx%d in a %dx%d window: %s\n", r[2], r[3], W, H, path);
    free(px);
}

int main(int argc, char **argv) {
    memcpy(g_tkb, g_tkb_def, sizeof g_tkb);
    const char *dir = argc > 1 ? argv[1] : "/tmp";
    char ini[300], buf[64];
    snprintf(ini, sizeof ini, "%s/graphics_test.ini", dir);
    mkdir(dir, 0755);
    /* a file of CRLF lines with comments, an unknown key, a key twice, no newline at the end */
    spit(ini, "; comment = not a key\r\nwindow = windowed\r\nvsync   =   auto   \r\nmystery = 7\r\naspect_ratio = 21:9\r\nhud_area = 16:9\r\nhud = off\r\n[section]\r\nvsync = clock\r\nresolution_scale = 1.0");
    setenv("HL_GRAPHICS_CONFIG", ini, 1);
    /* a value not in a row's list (v0.5.2's 1.4, a hand-edited 16:10): the nearest one that way; none: left / right stay */
    int rs = row_of("resolution_scale"), ws = row_of("size");
    snprintf(g_raw[rs], sizeof g_raw[rs], "1.4");
    assert(!strcmp(k_rows[rs].val[nearest(rs, 1, 0)], "1.6") && !strcmp(k_rows[rs].val[nearest(rs, -1, 0)], "1.2"));
    snprintf(g_raw[rs], sizeof g_raw[rs], "9");
    assert(nearest(rs, 1, 0) == -1 && nearest(rs, 1, 1) == 0 && !strcmp(k_rows[rs].val[nearest(rs, -1, 0)], "3.0"));
    snprintf(g_raw[ws], sizeof g_raw[ws], "1280x800");
    assert(!strcmp(k_rows[ws].val[nearest(ws, -1, 0)], "1280x720") && !strcmp(k_rows[ws].val[nearest(ws, 1, 0)], "1600x900"));
    int vs = row_of("vsync");                              /* a number in a row of words: the ends, as before */
    snprintf(g_raw[vs], sizeof g_raw[vs], "1");
    assert(nearest(vs, 1, 0) == 0 && nearest(vs, -1, 0) == row_count(vs) - 1);
    g_raw[rs][0] = g_raw[ws][0] = g_raw[vs][0] = 0;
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
    char *s = slurp(ini);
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
    /* opening from the pad: Start + Select together, not one of them and not the sticks */
    assert(pcmenu_gate(0, 0x30) == 0 && pcmenu_gate(0, 0) == 0 && pcmenu_gate(0, 1u << 10) == 0 && pcmenu_gate(0, 1u << 11) == 0 && !g_open);
    assert(pcmenu_gate(0, 0) == 0 && pcmenu_gate(0, 0xc00) == 1 && g_open);
    InterlockedExchange(&g_open, 0); Sleep(200);
    /* the menu's rows from that file; changes through the menu */
    menu_open("test");                              /* (its thread runs on with the stubs' idle input) */
    int vsr = row_of("vsync");
    {   /* the HDR rows after HDR show only while the picture goes out as HDR */
        int hdrr = row_of("hdr"), hfmt = row_of("hdr_format"), hpw = row_of("hdr_paper_white"), hpk = row_of("hdr_peak"), hgam = row_of("hdr_gamma");
        assert(hdrr >= 0 && hfmt >= 0 && hpw >= 0 && hpk >= 0 && hgam >= 0);
        assert(row_on(hdrr) && !row_on(hfmt) && !row_on(hpw) && !row_on(hpk) && !row_on(hgam));
        g_hdr_on = 1;
        assert(row_on(hdrr) && row_on(hfmt) && row_on(hpw) && row_on(hpk) && row_on(hgam));
        g_hdr_on = 0;
        ((GfxOptions *)gfx_options())->hdr_scrgb = 1;      /* scRGB asked for, SDR given: the format row stays to undo it */
        assert(row_on(hfmt) && !row_on(hpw) && !row_on(hgam));
        int was_hdr = gfx_options()->hdr;
        ((GfxOptions *)gfx_options())->hdr = 1; assert(!row_on(hfmt));      /* HDR Off: no format to undo */
        ((GfxOptions *)gfx_options())->hdr = was_hdr;
        Sleep(100); AcquireSRWLockExclusive(&g_lock); g_sel = hfmt; ((GfxOptions *)gfx_options())->hdr_scrgb = 0; ReleaseSRWLockExclusive(&g_lock);
        Sleep(100); assert(g_sel == hdrr);                 /* HDR10 picked in SDR: the format row hides and the menu's thread moves off it */
    }
    assert(!strcmp(k_rows[rs].val[g_cur[rs]], "1.6"));
    assert(gfx_options()->aniso == 16 && gfx_options()->texture_lod_bias == -1.0f);      /* fixed: the file's anisotropic_filtering = 8 is not used */
    change(vsr, 1, 0); assert(gfx_options()->present == 4 && g_vsync_applied == 1 && (g_work & 2));      /* auto -> display */
    pcmenu_take_work(); change(rs, 1, 0); assert(row_restart(rs) && !(g_work & 4));      /* 1.6 -> 2.0: applies when the panel closes */
    change(rs, 1, 0); change(rs, 1, 0); change(rs, 1, 0); assert(g_cur[rs] == 10);      /* 3.0, the last: right stops there */
    change(rs, 1, 1); assert(g_cur[rs] == 0);              /* A goes round */
    {   /* issue 142: the value shows the height rendered, 720p scenes in handheld; console_mode is a row that applies at the next start */
        GfxOptions *go = (GfxOptions *)gfx_options();
        int was = go->handheld, cm = row_of("console_mode");
        go->handheld = 0; assert(!strcmp(val_name(rs), "0.4 \xC3\x97 (432p)"));
        go->handheld = 1; assert(!strcmp(val_name(rs), "0.4 \xC3\x97 (288p)"));
        go->handheld = was;
        assert(k_rows[cm].apply == A_RESTART && k_rows[cm].page == 0 && !strcmp(k_rows[cm].val[1], "handheld"));
    }
    g_sel = rs; g_ver++;
    panel(dir, "pcmenu_1280x720", 1280, 720);
    panel(dir, "pcmenu_3840x2160", 3840, 2160);
    g_sel = vsr; g_ver++;
    panel(dir, "pcmenu_1920x1080", 1920, 1080);
    /* closing: every player reads an idle pad until that player has let go (player 2 = a keyboard holding Esc = Plus) */
    InterlockedExchange(&g_open, 0); Sleep(200);           /* the menu's thread ends: what it does at a close */
    assert(g_release == 0xff && !g_guest_frozen && (g_work & 4) && !row_restart(rs));
    pcmenu_take_work();
    assert(pcmenu_gate(1, 1u << 10) == 1);                 /* player 2 still holds Plus: not given */
    assert(pcmenu_gate(0, 0) == 0);                        /* player 1 let go: its input is back at once */
    assert(pcmenu_gate(1, 1u << 10) == 1);                 /* player 1's release does not free player 2 */
    assert(pcmenu_gate(1, 0) == 0 && pcmenu_gate(1, 1u << 10) == 0);      /* let go, then a new press reaches the game */
    assert(pcmenu_gate(0, 1u << 0) == 0);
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
    {   /* the performance overlay: shown while frame_time_overlay is on and the menu is closed, at the top right, its words in the font's subset */
        int r[4], W = 1280, H = 720, ov = row_of("frame_time_overlay");
        unsigned gen;
        assert(ov >= 0 && !g_open && !pcmenu_kind());
        pcmenu_perf(60, 16.67, 0);
        assert(!pcmenu_kind());                            /* off: nothing */
        assert(gfx_option_set("frame_time_overlay", "on") && gfx_options()->overlay && pcmenu_kind() == 2);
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
        assert(pcmenu_kind() == 2 && pcmenu_panel_size(W, H, r, &gen) && r[0] > W / 2 && r[0] + r[2] <= W);
        w0 = r[2];
        assert(gfx_option_set("frame_time_overlay", "on") && pcmenu_panel_size(W, H, r, &gen) && r[2] > w0);      /* "60 fps  16.7 ms  |  ray tracing: OFF" */
        pcmenu_note(k_modes[1]);                           /* the longest one still fits the picture */
        assert(pcmenu_panel_size(W, H, r, &gen) && r[0] >= 0 && r[0] + r[2] <= W);
        g_note_until = 0;                                  /* its time is over: the overlay alone, drawn again */
        assert(pcmenu_kind() == 2 && pcmenu_panel_size(W, H, r, &gen) && r[2] < w0);
        assert(gfx_option_set("frame_time_overlay", "off") && !pcmenu_kind());
    }
    {   /* language row: all 14 labels render in the embedded font subset, writes to graphics.ini, requires restart */
        int lr = row_of("language");
        assert(lr >= 0 && row_count(lr) == 14 && k_rows[lr].apply == A_RESTART);
        for (int k = 0; k < row_count(lr); k++)
            for (const char *c = k_rows[lr].name[k]; *c; c++)
                assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_head, *c));
        assert(g_cur[lr] == 0 && !row_restart(lr));
        change(lr, 1, 0); change(lr, 1, 0); change(lr, 1, 0);      /* auto -> en-US -> en-GB -> es */
        assert(!strcmp(k_rows[lr].val[g_cur[lr]], "es") && row_restart(lr));
        assert(gfx_ini_get("language", buf, sizeof buf) && !strcmp(buf, "es"));
        change(lr, 1, 0);                                          /* es -> es-419 */
        assert(!strcmp(k_rows[lr].val[g_cur[lr]], "es-419") && row_restart(lr));
        assert(gfx_ini_get("language", buf, sizeof buf) && !strcmp(buf, "es-419"));
    }
    {   /* #132 audio output row: stereo by default, surround is written to graphics.ini and needs a restart */
        int ar = row_of("audio_output");
        assert(ar >= 0 && row_count(ar) == 2 && k_rows[ar].apply == A_RESTART && g_cur[ar] == 0 && !gfx_options()->surround);
        change(ar, 1, 0);
        assert(row_restart(ar) && gfx_ini_get("audio_output", buf, sizeof buf) && !strcmp(buf, "surround"));
    }
    {   /* volume row: live, 0 .. 200 % in the file, clamped to 0 .. 2 */
        int vo = row_of("volume");
        assert(vo >= 0 && row_count(vo) == 9 && k_rows[vo].apply == A_LIVE && gfx_options()->volume == 1.0f);
        assert(gfx_option_set("volume", "150") && gfx_options()->volume == 1.5f && gfx_option_set("volume", "999") && gfx_options()->volume == 2.0f);
        assert(gfx_option_set("volume", "100") && gfx_options()->volume == 1.0f);
    }
    {   /* hud_upscale (from Moon River #107): off / 2x / 4x, applies live */
        int hur = row_of("hud_upscale");
        assert(hur >= 0 && row_count(hur) == 3 && k_rows[hur].apply == A_LIVE);
        for (const char *c = k_rows[hur].label; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); }
        for (int k = 0; k < row_count(hur); k++)
            for (const char *c = k_rows[hur].name[k]; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); }
        for (const char *c = k_rows[hur].help; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_ui, cp)); }
        assert(gfx_options()->hud_upscale == 0 && !strcmp(k_rows[hur].val[g_cur[hur]], "off") && !row_restart(hur));
        change(hur, 1, 0); assert(gfx_options()->hud_upscale == 2 && !row_restart(hur) && gfx_ini_get("hud_upscale", buf, sizeof buf) && !strcmp(buf, "2x"));
        change(hur, 1, 0); assert(gfx_options()->hud_upscale == 4 && !row_restart(hur) && gfx_ini_get("hud_upscale", buf, sizeof buf) && !strcmp(buf, "4x"));
        assert(gfx_option_set("hud_upscale", "bogus") && gfx_options()->hud_upscale == 0);
        set_value(hur, 0); assert(gfx_options()->hud_upscale == 0 && gfx_ini_get("hud_upscale", buf, sizeof buf) && !strcmp(buf, "off"));
    }
    {   /* Moon River #133: graphics_preset Low / Medium / High / Ultra set keys, never lock them; Custom when the keys match none */
        int gp = row_of("graphics_preset"), rsr = row_of("resolution_scale"), shr = row_of("shadow_scale"), hur = row_of("hud_upscale"), dbr = row_of("deband");
        const GfxOptions *o = gfx_options();
        const int pv = o->present;
        assert(gp >= 0 && row_count(gp) == GFX_PRESET_COUNT && shr >= 0 && dbr >= 0);
        assert(!g_lock_why[gp] && !g_lock_why[rsr] && !g_lock_why[shr] && !g_lock_why[hur] && !g_lock_why[dbr]);
        assert(g_cur[gp] == gfx_preset_match(o));
        set_value(gp, 0);                                  /* Low */
        assert(g_cur[gp] == 0 && !strcmp(val_name(gp), "Low") && fabsf(o->scale - 0.5f) < 1e-4f && o->shadow_scale == 1.0f && o->hud_upscale == 0 && o->no_deband);
        assert(!strcmp(k_rows[rsr].val[g_cur[rsr]], "0.5") && !strcmp(k_rows[dbr].val[g_cur[dbr]], "off") && o->aniso == 16 && o->present == pv);      /* vsync and filtering untouched */
        set_value(dbr, 0);                                 /* a key changed by hand: Custom, back again: Low */
        assert(g_cur[gp] == -1 && !strcmp(val_name(gp), "Custom"));
        set_value(dbr, 1);
        assert(g_cur[gp] == 0);
        change(gp, 1, 0);                                  /* Medium: the file's defaults */
        assert(g_cur[gp] == 1 && fabsf(o->scale - 1.0f) < 1e-4f && !o->no_deband && o->hud_upscale == 0);
        set_value(gp, 2);
        assert(g_cur[gp] == 2 && fabsf(o->scale - 1.6f) < 1e-4f && o->shadow_scale == 2.0f && o->hud_upscale == 2 && !strcmp(k_rows[hur].val[g_cur[hur]], "2x"));
        set_value(gp, 3);
        assert(g_cur[gp] == 3 && !strcmp(val_name(gp), "Ultra") && fabsf(o->scale - 2.0f) < 1e-4f && o->shadow_scale == 4.0f && o->hud_upscale == 4);
        set_value(rsr, 0);                                 /* 0.4: Custom; left / right from Custom go to Low / Ultra */
        assert(g_cur[gp] == -1 && nearest(gp, 1, 0) == 0 && nearest(gp, -1, 0) == 3);
        /* an older file's profile = low sets nothing any more */
        assert(gfx_option_set("profile", "low") && fabsf(o->scale - 0.4f) < 1e-4f && o->aniso == 16 && o->present == pv);
        set_value(gp, 1);                                  /* back to Medium for the rest */
        assert(g_cur[gp] == 1 && fabsf(o->scale - 1.0f) < 1e-4f);
        /* a key an environment variable sets is left as it is in the file, and its locked row is not moved */
        setenv("HL_SHADOW_SCALE", "2", 1); g_lock_why[shr] = 1;
        set_value(gp, 3);
        assert(gfx_ini_get("shadow_scale", buf, sizeof buf) && !strcmp(buf, "1") && !strcmp(k_rows[shr].val[g_cur[shr]], "1") && gfx_ini_get("hud_upscale", buf, sizeof buf) && !strcmp(buf, "4x"));
        set_value(gp, 1);
        unsetenv("HL_SHADOW_SCALE"); g_lock_why[shr] = 0;
    }
    {   /* upscaling, frame generation, Controls page, and Quit to desktop */
        int up = row_of("upscaler"), sh = row_of("sharpness"), fg = row_of("frame_generation"), ctl = row_of("controls"), qt = row_of("quit"), b0 = row_of("bind_strobulb"), bp = row_of("bind_preset");
        assert(up >= 0 && row_count(up) == 21 && sh >= 0 && fg >= 0 && ctl >= 0 && qt >= 0 && b0 >= 0 && bp >= 0);
        assert(activate(qt, 1) == 1 && g_quit_ask == 1 && g_quit_called == 0);
        assert(activate(qt, 1) == 1 && g_quit_called == 1);
        g_quit_ask = 0;
        assert(activate(ctl, 1) == 1 && g_page == 2);
        change(b0, 1, 0);                                          /* Strobulb A -> B (swaps B -> A) */
        assert(g_bind_on && g_bind_buf[RB_A] == RB_B && g_bind_buf[RB_B] == RB_A && g_cur[bp] == -1);
        set_value(bp, 0);                                          /* reset back to Default */
        assert(!g_bind_on && g_cur[bp] == 0 && g_cur[b0] == RB_A);
        page_go(1, 2);
        assert(g_page == 1 && g_sel == ctl);
        page_go(0, 0);
        assert(g_page == 0 && k_rows[g_sel].page == 0);
    }
    {   /* deadzone row: all 11 labels + help render in embedded font subsets, applies live, nearest handles hand-edited values */
        int dz = row_of("deadzone");
        assert(dz >= 0 && row_count(dz) == 11 && k_rows[dz].apply == A_DEADZONE);
        for (int k = 0; k < row_count(dz); k++)
            for (const char *c = k_rows[dz].name[k]; *c; c++)
                assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_head, *c));
        for (const char *c = k_rows[dz].help; *c; c++)
            assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_ui, *c));
        assert(g_cur[dz] == 2 && !strcmp(k_rows[dz].val[g_cur[dz]], "0.10") && !row_restart(dz));
        change(dz, 1, 0); change(dz, 1, 0);                        /* 0.10 -> 0.15 -> 0.20 */
        assert(!strcmp(k_rows[dz].val[g_cur[dz]], "0.20") && !strcmp(g_deadzone, "0.20") && !row_restart(dz));
        snprintf(g_raw[dz], sizeof g_raw[dz], "0.12");
        assert(!strcmp(k_rows[dz].val[nearest(dz, -1, 0)], "0.10") && !strcmp(k_rows[dz].val[nearest(dz, 1, 0)], "0.15"));
        g_raw[dz][0] = 0;
    }
    {   /* invert_camera_x / invert_camera_y rows: labels + values + help render in embedded font subsets, apply live */
        int ix = row_of("invert_camera_x"), iy = row_of("invert_camera_y");
        assert(ix >= 0 && iy >= 0 && row_count(ix) == 2 && row_count(iy) == 2 && k_rows[ix].apply == A_INV_CAM_X && k_rows[iy].apply == A_INV_CAM_Y);
        int rows[2] = {ix, iy};
        for (int r = 0; r < 2; r++) {
            for (const char *c = k_rows[rows[r]].label; *c; c++)
                assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_head, *c));
            for (int k = 0; k < row_count(rows[r]); k++)
                for (const char *c = k_rows[rows[r]].name[k]; *c; c++)
                    assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_head, *c));
            for (const char *c = k_rows[rows[r]].help; *c; c++)
                assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_ui, *c));
        }
        assert(g_cur[ix] == 0 && g_cur[iy] == 0 && !row_restart(ix) && !row_restart(iy));
        change(ix, 1, 0); change(iy, 1, 0);
        assert(!strcmp(k_rows[ix].val[g_cur[ix]], "on") && !strcmp(g_inv_cam_x, "on") && !row_restart(ix));
        assert(!strcmp(k_rows[iy].val[g_cur[iy]], "on") && !strcmp(g_inv_cam_y, "on") && !row_restart(iy));
        change(ix, -1, 0); change(iy, -1, 0);
        assert(!strcmp(g_inv_cam_x, "off") && !strcmp(g_inv_cam_y, "off"));
    }
    {   /* hd_rumble row (#224): label + values + help render in embedded font subsets, defaults on, applies live */
        int hr = row_of("hd_rumble");
        assert(hr >= 0 && row_count(hr) == 2 && k_rows[hr].apply == A_HD_RUMBLE);
        for (const char *c = k_rows[hr].label; *c; c++)
            assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_head, *c));
        for (int k = 0; k < row_count(hr); k++)
            for (const char *c = k_rows[hr].name[k]; *c; c++)
                assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_head, *c));
        for (const char *c = k_rows[hr].help; *c; c++)
            assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_ui, *c));
        assert(g_cur[hr] == 0 && !strcmp(k_rows[hr].val[g_cur[hr]], "on") && !row_restart(hr));
        change(hr, 1, 0);
        assert(!strcmp(k_rows[hr].val[g_cur[hr]], "off") && !strcmp(g_hd_rumble, "off") && !row_restart(hr));
        change(hr, -1, 0);
        assert(!strcmp(g_hd_rumble, "on"));
    }
    {   /* xbox_buttons row: its text renders in the embedded font subsets, defaults to plain, applies live */
        int xr = row_of("xbox_buttons");
        assert(xr >= 0 && row_count(xr) == 2 && k_rows[xr].apply == A_XBOX_BUTTONS && k_rows[xr].page == 1);
        for (const char *c = k_rows[xr].label; *c; c++) assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_head, *c));
        for (const char *c = k_rows[xr].help; *c; c++) assert(*c == ' ' || stbtt_FindGlyphIndex(&g_f_ui, *c));
        assert(g_cur[xr] == 0 && !row_restart(xr));
        change(xr, 1, 0);
        assert(!strcmp(g_xbox_buttons, "coloured"));
        change(xr, -1, 0);
        assert(!strcmp(g_xbox_buttons, "plain"));
    }
    {   /* shadow_scale: 1x / 2x / 4x, glyphs in embedded font subsets, applies when panel closes (A_SCALE) */
        int shr = row_of("shadow_scale");
        assert(shr >= 0 && row_count(shr) == 3 && k_rows[shr].apply == A_SCALE);
        for (const char *c = k_rows[shr].label; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); }
        for (int k = 0; k < row_count(shr); k++)
            for (const char *c = k_rows[shr].name[k]; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); }
        for (const char *c = k_rows[shr].help; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_ui, cp)); }
        menu_open("shadow_test");
        pcmenu_take_work();
        assert(gfx_options()->shadow_scale == 1.0f && g_cur[shr] == 0 && !row_restart(shr));
        change(shr, 1, 0); assert(gfx_options()->shadow_scale == 2.0f && row_restart(shr) && !(g_work & 4));
        change(shr, 1, 0); assert(gfx_options()->shadow_scale == 4.0f && row_restart(shr) && !(g_work & 4));
        InterlockedExchange(&g_open, 0); Sleep(200);
        assert((g_work & 4) && !row_restart(shr));
        pcmenu_take_work();
        set_value(shr, 0); assert(gfx_options()->shadow_scale == 1.0f && (g_work & 4));
        pcmenu_take_work();
    }
    {   /* ray_tracing: Off / Path tracing / Hybrid, labeled Experimental, glyphs in embedded font subsets, requires restart */
        int rtr = row_of("ray_tracing");
        assert(rtr >= 0 && row_count(rtr) == 3 && k_rows[rtr].apply == A_RESTART && k_rows[rtr].page == 0);
        assert(strstr(k_rows[rtr].label, "Experimental") != NULL);
        for (const char *c = k_rows[rtr].label; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); }
        for (int k = 0; k < row_count(rtr); k++)
            for (const char *c = k_rows[rtr].name[k]; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); }
        for (const char *c = k_rows[rtr].help; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_ui, cp)); }
        assert(g_cur[rtr] == 0 && !gfx_options()->ray_tracing && !row_restart(rtr));
        change(rtr, 1, 0);
        assert(!strcmp(k_rows[rtr].val[g_cur[rtr]], "path_tracing") && row_restart(rtr));
        assert(gfx_ini_get("ray_tracing", buf, sizeof buf) && !strcmp(buf, "path_tracing"));
        change(rtr, 1, 0);
        assert(!strcmp(k_rows[rtr].val[g_cur[rtr]], "hybrid") && row_restart(rtr));
        assert(gfx_ini_get("ray_tracing", buf, sizeof buf) && !strcmp(buf, "hybrid"));
        set_value(rtr, 0);
        assert(!strcmp(k_rows[rtr].val[g_cur[rtr]], "off") && !row_restart(rtr));
        assert(gfx_ini_get("ray_tracing", buf, sizeof buf) && !strcmp(buf, "off"));
    }
    {   /* Graphics / Controls tabs + Button bindings sub-page: glyphs, row partition, tab rects */
        static const char *const k_tab_lbl[] = {"Graphics", "Controls", "Button bindings"};
        for (int t = 0; t < 3; t++)
            for (const char *c = k_tab_lbl[t]; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); }
        static const char *const k_tab_hint[] = {"Tab", "L / R", "L1 / R1", "LB / RB"};
        for (int t = 0; t < 4; t++)
            for (const char *c = k_tab_hint[t]; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_ui, cp)); }
        assert(k_rows[row_of("resolution_scale")].page == 0 && k_rows[row_of("shadow_scale")].page == 0);
        assert(k_rows[row_of("button_prompts")].page == 1 && k_rows[row_of("deadzone")].page == 1 && k_rows[row_of("controls")].page == 1);
        assert(k_rows[row_of("bind_preset")].page == 2 && k_rows[row_of("bind_strobulb")].page == 2);
        menu_open("tabs_test");
        page_go(0, 0); g_ver++;
        panel(dir, "pcmenu_tab_graphics_1920x1080", 1920, 1080);
        assert(g_tab_r[0][2] > 0 && g_tab_r[1][2] > 0 && g_tab_r[1][0] > g_tab_r[0][0] + g_tab_r[0][2]);
        int gfx_h = g_row_h, first = g_sel, top_y = g_row_y[first], last = -1, gap = -1;
        for (int i = 0; i < NROW; i++) if (row_on(i)) last = i;
        for (int i = first + 1; gap < 0 && i < NROW; i++) if (g_row_y[i] >= 0) gap = g_row_y[i] - g_row_y[first];
        assert(g_row_y[first] >= 0 && g_row_y[last] < 0 && gap > g_row_h);      /* more Graphics rows than fit: the rest below */
        assert(g_sb_r[2] > 0 && g_sb_r[0] >= g_row_x1[first]);                  /* and a scrollbar right of them */
        g_sel = last; g_ver++;
        panel(dir, "pcmenu_tab_graphics_end_1920x1080", 1920, 1080);
        assert(g_row_y[last] >= 0 && g_row_y[first] < 0 && g_row_h == gfx_h);
        page_go(1, 0); g_ver++;
        panel(dir, "pcmenu_tab_controls_1920x1080", 1920, 1080);
        assert(g_page == 1 && g_row_y[row_of("button_prompts")] >= 0 && g_row_y[row_of("resolution_scale")] < 0);
        assert(g_row_h == gfx_h && g_row_y[row_of("button_prompts")] == top_y && g_sb_r[2] == 0);      /* one row size and place on both tabs */
        page_go(2, 0); g_ver++;
        panel(dir, "pcmenu_tab_bindings_1920x1080", 1920, 1080);
        assert(g_page == 2 && g_tab_r[0][2] == 0 && g_row_y[row_of("bind_strobulb")] >= 0);
        InterlockedExchange(&g_open, 0); Sleep(200);
        pcmenu_take_work();
    }
    {   /* Witch Time issue 338: the Rebind keys page. A key taken from another action changes places with it, and that action keeps its second key */
        int kbr = row_of("kb_controls"), rst = row_of("kb_reset"), sens = row_of("mouse_sensitivity"), a = row_of("kb_strobulb"), zr = row_of("kb_suction"), camr = row_of("kb_cam_r");
        for (int i = 0; i < NROW; i++) {
            if (k_rows[i].page != 3 && i != kbr) continue;
            for (const char *c = k_rows[i].label; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); }
            for (int k = 0; k < row_count(i); k++)
                for (const char *c = k_rows[i].name[k]; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); }
            for (const char *c = k_rows[i].help; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_ui, cp)); }
        }
        for (int vk = 1; vk < 256; vk++) { char lb[24]; for (const char *c = kb_vk_label(vk, lb, sizeof lb); *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); } }
        menu_open("keys_test");
        AcquireSRWLockExclusive(&g_lock);
        page_go(1, 0);
        assert(row_on(kbr) && k_rows[kbr].slot == 3 && activate(kbr, 1) && g_page == 3 && g_sel == rst && !row_on(kbr));
        { int n = 0; for (int i = 0; i < NROW; i++) n += row_on(i); assert(n == 29); }
        g_ver++;
        ReleaseSRWLockExclusive(&g_lock);
        panel(dir, "pcmenu_keys_1920x1080", 1920, 1080);
        change(sens, 1, 0); assert(fabsf(g_msens - 1.25f) < 0.01f && g_cur[sens] == 4);
        change(a, 1, 0); change(a, -1, 1); assert(g_tkb[0] == g_tkb_def[0]);      /* left / right step through nothing on a key row */
        AcquireSRWLockExclusive(&g_lock); g_sel = zr; g_kb_col = 0; activate(zr, 1); ReleaseSRWLockExclusive(&g_lock);
        assert(g_cap == zr && g_cap_col == 0);
        g_any_vk = VK_RETURN; Sleep(100); assert(g_cap == zr);      /* held from before (the Enter that opened it) */
        g_any_vk = 0; Sleep(100); g_any_vk = VK_RBUTTON; Sleep(100); g_any_vk = 0; Sleep(100);
        assert(g_cap < 0 && g_tkb[RB_ZR] == VK_RBUTTON && g_tkb[RB_A] == TKB2(VK_SHIFT, VK_RETURN) && g_sel == zr);      /* Mouse 2 and Shift changed places; Enter still confirms */
        AcquireSRWLockExclusive(&g_lock);
        kb_assign(0, 0, VK_RETURN); assert(g_tkb[0] == TKB2(VK_RETURN, VK_SHIFT));      /* a row's own other key: the two change places */
        kb_assign(0, 1, 0); assert(g_tkb[0] == VK_RETURN);                              /* Del */
        kb_assign(0, 1, 'K'); assert(g_tkb[0] == TKB2(VK_RETURN, 'K') && g_tkb[23] == 0);      /* a second key taken from a row with one key: that row is left without */
        g_sel = camr; g_kb_col = 1; g_ver++;
        ReleaseSRWLockExclusive(&g_lock);
        panel(dir, "pcmenu_keys_end_1920x1080", 1920, 1080);
        assert(g_first > 0 && g_row_y[camr] >= 0 && g_row_y[rst] < 0 && g_pill_x[camr][1] > g_pill_x[camr][0] && g_sb_r[2] > 0);
        AcquireSRWLockExclusive(&g_lock);
        assert(activate(rst, 1) && g_tkb[0] != g_tkb_def[0] && !strcmp(val_name(rst), "Confirm?"));
        assert(activate(rst, 1) && !memcmp(g_tkb, g_tkb_def, sizeof g_tkb) && g_mcam && fabsf(g_msens - 1.0f) < 0.01f && g_cur[a] == g_tkb_def[0]);
        page_go(1, 3); assert(g_sel == kbr);                    /* back from the keys: their way in is chosen */
        ReleaseSRWLockExclusive(&g_lock);
        InterlockedExchange(&g_open, 0); Sleep(200);
        pcmenu_take_work();
    }
    {   /* Multiplayer sub-page (page 4): glyphs, live option apply, invite/copy/join/leave actions */
        int mpp = row_of("mp_menu"), mpm = row_of("multiplayer"), mppv = row_of("steam_lobby_privacy");
        int mpi = row_of("mp_invite"), mpc = row_of("mp_copy_code"), mpj = row_of("mp_join_clip"), mpl = row_of("mp_leave");
        assert(mpp >= 0 && mpm >= 0 && mppv >= 0 && mpi >= 0 && mpc >= 0 && mpj >= 0 && mpl >= 0);
        for (int i = 0; i < NROW; i++) {
            if (k_rows[i].page != 4 && i != mpp) continue;
            for (const char *c = k_rows[i].label; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); }
            for (int k = 0; k < row_count(i); k++)
                for (const char *c = k_rows[i].name[k]; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_head, cp)); }
            for (const char *c = k_rows[i].help; *c; ) { int cp = utf8(&c); assert(cp == ' ' || stbtt_FindGlyphIndex(&g_f_ui, cp)); }
        }
        menu_open("mp_test");
        AcquireSRWLockExclusive(&g_lock);
        page_go(0, 0);
        assert(g_mp_inited_stub == 0);                          /* #219: opening F1 must not init Steamworks until Multiplayer page is opened */
        assert(row_on(mpp) && activate(mpp, 1) && g_page == 4);
        assert(g_mp_inited_stub == 1);
        int prev_app = g_mp_applied;
        change(mpm, 1, 0); assert(g_mp_applied == prev_app + 1);
        change(mppv, 1, 0); assert(g_mp_applied == prev_app + 2);
        assert(activate(mpi, 1) && g_mp_invited == 1);
        assert(activate(mpc, 1) && !strcmp(g_clip, "HL-TEST1234"));
        assert(activate(mpj, 1) && strstr(g_mp_msg, "HL-TEST1234") != NULL);
        assert(activate(mpl, 1) && g_mp_left == 1);
        g_ver++;
        ReleaseSRWLockExclusive(&g_lock);
        panel(dir, "pcmenu_mp_1920x1080", 1920, 1080);
        AcquireSRWLockExclusive(&g_lock);
        page_go(0, 4); assert(g_page == 0 && g_sel == mpp);
        ReleaseSRWLockExclusive(&g_lock);
        InterlockedExchange(&g_open, 0); Sleep(200);
        pcmenu_take_work();
    }
    printf("pcmenu self-test: all checks passed\n");
    return 0;
}
