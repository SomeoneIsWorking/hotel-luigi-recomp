/* What the port draws over the game, and the options its pages of the game's Settings change (pcmenu_rows.h).
 *   - The options: keys of graphics.ini and controllers.ini. A change is written at once (gfx_option_set, nnpad_*_set: comments and
 *     other keys kept) and counts at once; the picture's size when the pages close. A key set by an environment variable stays.
 *   - Drawn over the running game: the performance overlay (frame_time_overlay), a short note, a debug menu's list.
 *   - Drawn over the held game: the first-start screen, and a screen that covers it (pcmenu_cover_*: the Guide and the like).
 *     Holding it: every guest thread stops at its next SDK call (hostrt.c g_guest_frozen), and the game's pad reads get an
 *     idle pad, afterwards too until the buttons that closed the screen are let go (pcmenu_gate).
 * Everything is BGRA pixels made on the CPU; nvn_vk_pcmenu.c copies them over the picture. Text: stb_truetype with subsets of
 * Russo One and M PLUS Rounded 1c (SIL OFL 1.1, third_party/OFL-*.txt).
 * HL_PCMENU_SHOT=<folder> (tests) saves what is shown. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "gfx_options.h"
#include "rebind.h"
#include "pcmenu_rows.h"
#include "upscaler_support.h"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"

static const unsigned char k_font_head[] = {               /* Russo One (SIL OFL 1.1, third_party/OFL-RussoOne.txt): titles, the overlay */
#embed "third_party/RussoOne-pcmenu.ttf"
};
static const unsigned char k_font_ui[] = {                 /* M PLUS Rounded 1c ExtraBold (SIL OFL 1.1, third_party/OFL-MPLUSRounded1c.txt): the rest */
#embed "third_party/MPLUSRounded1c-pcmenu.ttf"
};

extern volatile LONG g_guest_frozen;                       /* hostrt.c */
int nnhid_menu_key(int vk);                                /* nnhid.c */
int nnhid_menu_any_vk(void);                               /* the first key or mouse button down that can be bound */
volatile LONG pcmenu_rt_key;                       /* [hotelluigi] F6 presses not yet taken by nvn_vk_rt.c (rt_present) */
volatile LONG pcmenu_rt_edit;                      /* [hotelluigi] the light editor's keys held (nvn_vk_rt.c rt_edit: RTE_*, in pcmenu_gate's order) */
int nvn_front_post_pcmenu(void);                           /* nvn_gl.c: 0 = not the Vulkan renderer */
float rs_display_scale(void);                              /* nvn_vk_draw.c: resolution_scale = display */
unsigned nvn_vk_gpu_vendor(void);                          /* nvn_vk.c: the PCI vendor of the GPU in use, 0 off Vulkan */
void display_frame_rate_apply(void);                       /* display.c */
void lm3_frame_rate_apply(void);                           /* [lm3] games/lm3/runtime/lm3_imports.c: the game's frame time constants */
int display_window_apply(void);
void mp_options_changed(void);                             /* mp_net.c */
void display_quit(void);
void display_mouse_want(int on);
int display_mouse_wheel_take(void);
int nnpad_mouse_cfg(float *sens, int *invert);             /* nnpad_sdl.c */
int nnpad_mouse_sens_set(const char *val);
int nnpad_kb_vk(int idx);
int nnpad_kb_set(int idx, int vk_packed);
int nnpad_kb_reset(void);
const char *nnpad_deadzone_setting(void);
int nnpad_deadzone_set(const char *val);
const char *nnpad_invert_camera_x_setting(void);
int nnpad_invert_camera_x_set(const char *val);
const char *nnpad_invert_camera_y_setting(void);
int nnpad_invert_camera_y_set(const char *val);
int nnpad_button_prompts(void);
int nnpad_prompts_by_letter(void);
int nnpad_bind_get(unsigned char *out);
int nnpad_bind_set(const unsigned char *b);

/* A_LIVE and A_SCALE: keys of graphics.ini, as A_RATE, A_WINDOW and A_ONLINE, which have more to apply. A_DEADZONE .. A_KB: of controllers.ini.
 * A_SCALE counts when the pages close. A_QUIT, A_PRESET and A_KB_RESET are pressed, not changed. */
enum { A_LIVE, A_RATE, A_WINDOW, A_ONLINE, A_SCALE, A_QUIT, A_DEADZONE, A_INV_CAM_X, A_INV_CAM_Y, A_MOUSE_SENS, A_PRESET, A_BIND, A_KB_RESET, A_KB };
#define ROW_VALUES 12
typedef struct {
    const char *key, *label, *env, *dflt;                  /* dflt: the reader's value when the key is not in the file */
    int apply;
    const char *val[ROW_VALUES], *name[ROW_VALUES];
    int slot;                                              /* A_BIND: Pro button 0..15; A_KB: [keyboard] binding 0..24 (nnpad_kb_vk) */
} Row;
#define BIND(key, label, slot) {key, label, NULL, NULL, A_BIND, {0}, {0}, slot}
#define KB(key, label, slot) {key, label, NULL, NULL, A_KB, {0}, {0}, slot}
static const Row k_rows[] = {
    {"window", "Display mode", NULL, "windowed", A_WINDOW,
     {"windowed", "borderless", "fullscreen"}, {"Windowed", "Borderless", "Fullscreen"}, 0},
    {"frame_rate", "Frame rate", NULL, "30", A_RATE,
     {"30", "40", "60", "90", "120", "144", "165", "240"}, {"30 fps", "40 fps", "60 fps", "90 fps", "120 fps", "144 fps", "165 fps", "240 fps"}, 0},
    {"resolution_scale", "Resolution", "HL_VK_SCALE", "1.0", A_SCALE,
     {"0.4", "0.5", "0.6", "0.75", "0.8", "1.0", "1.2", "1.6", "2.0", "2.4", "3.0", "display"}, {"0.4 \xC3\x97", "0.5 \xC3\x97", "0.6 \xC3\x97", "0.75 \xC3\x97", "0.8 \xC3\x97", "1.0 \xC3\x97", "1.2 \xC3\x97", "1.6 \xC3\x97", "2.0 \xC3\x97", "2.4 \xC3\x97", "3.0 \xC3\x97", "Match display"}, 0},
    {"upscaler", "Upscaling", "HL_UPSCALER", "off", A_SCALE,
     {"off", "fsr3", "dlss", "fsr4", "xess"}, {"Off", "FSR 3.1", "DLSS", "FSR 4", "XeSS"}, 0},
    {"upscaler_preset", "Upscaling: preset", "HL_UPSCALER_PRESET", "native", A_SCALE,
     {"native", "quality", "balanced", "performance", "ultra_performance"}, {"Native AA", "Quality", "Balanced", "Performance", "Ultra Performance"}, 0},
    {"frame_generation", "Frame generation", "HL_FRAMEGEN", "off", A_LIVE,
     {"off", "on"}, {"Off", "On"}, 0},
    {"hud", "HUD", NULL, "on", A_LIVE,
     {"on", "off"}, {"On", "Off"}, 0},
    {"volume", "Volume", NULL, "100", A_LIVE,
     {"0", "25", "50", "75", "100", "125", "150", "175", "200"}, {"Muted", "25 %", "50 %", "75 %", "100 %", "125 %", "150 %", "175 %", "200 %"}, 0},
    {"scarescraper_timer", "ScareScraper timer", NULL, "on", A_LIVE,
     {"on", "off"}, {"On", "Off"}, 0},
    {"scarescraper_traps", "ScareScraper traps", NULL, "on", A_LIVE,
     {"on", "off"}, {"On", "Off"}, 0},
    {"multiplayer", "Online play", "HL_MULTIPLAYER", "steam", A_ONLINE,
     {"steam", "lan", "off"}, {"Steam", "Local Network", "Off"}, 0},
    {"steam_lobby_privacy", "Who can join", NULL, "friends", A_ONLINE,
     {"friends", "public", "private"}, {"Friends", "Anyone", "Invited Only"}, 0},
    {"quit", "Quit to desktop", NULL, "quit", A_QUIT,
     {"quit"}, {"Quit"}, 0},
    {"deadzone", "Stick dead zone", NULL, "0.10", A_DEADZONE,
     {"0.00", "0.05", "0.10", "0.15", "0.20", "0.25", "0.30", "0.35", "0.40", "0.45", "0.50"}, {"0 %", "5 %", "10 %", "15 %", "20 %", "25 %", "30 %", "35 %", "40 %", "45 %", "50 %"}, 0},
    {"invert_camera_x", "Invert camera X", NULL, "off", A_INV_CAM_X,
     {"off", "on"}, {"Off", "On"}, 0},
    {"invert_camera_y", "Invert camera Y", NULL, "off", A_INV_CAM_Y,
     {"off", "on"}, {"Off", "On"}, 0},
    {"bind_preset", "Layout", NULL, "game", A_PRESET,
     {"game"}, {"Default"}, 0},
    BIND("bind_strobulb", "Strobulb / Interact", RB_A),
    BIND("bind_back", "Cancel / Back", RB_B),
    BIND("bind_dark", "Dark-Light Device", RB_X),
    BIND("bind_shot", "Suction Shot", RB_Y),
    BIND("bind_suction", "Poltergust Suction", RB_ZR),
    BIND("bind_blow", "Poltergust Blow", RB_ZL),
    BIND("bind_r", "Strobulb (Alt)", RB_R),
    BIND("bind_l", "Suction Shot (Alt)", RB_L),
    BIND("bind_gooigi", "Gooigi", RB_STICK_R),
    BIND("bind_l3", "Left Stick Press", RB_STICK_L),
    BIND("bind_pause", "Pause", RB_PLUS),
    BIND("bind_vboo", "Virtual Boo", RB_MINUS),
    BIND("bind_dleft", "D-Pad Left", RB_LEFT),
    BIND("bind_dup", "D-Pad Up", RB_UP),
    BIND("bind_dright", "D-Pad Right", RB_RIGHT),
    BIND("bind_ddown", "D-Pad Down", RB_DOWN),
    {"kb_reset", "Reset to defaults", NULL, "reset", A_KB_RESET,
     {"reset"}, {"Reset"}, 0},
    {"mouse_sensitivity", "Mouse sensitivity", NULL, "1.0", A_MOUSE_SENS,
     {"0.25", "0.5", "0.75", "1.0", "1.25", "1.5", "2.0", "2.5", "3.0"}, {"0.25 \xC3\x97", "0.5 \xC3\x97", "0.75 \xC3\x97", "1.0 \xC3\x97", "1.25 \xC3\x97", "1.5 \xC3\x97", "2.0 \xC3\x97", "2.5 \xC3\x97", "3.0 \xC3\x97"}, 0},
    KB("kb_strobulb", "Strobulb / Interact", RB_A),
    KB("kb_back", "Cancel / Back", RB_B),
    KB("kb_dark", "Dark-Light Device", RB_X),
    KB("kb_shot", "Suction Shot", RB_Y),
    KB("kb_suction", "Poltergust Suction", RB_ZR),
    KB("kb_blow", "Poltergust Blow", RB_ZL),
    KB("kb_r", "Strobulb (Alt)", RB_R),
    KB("kb_l", "Suction Shot (Alt)", RB_L),
    KB("kb_gooigi", "Gooigi", RB_STICK_R),
    KB("kb_l3", "Left Stick Press", RB_STICK_L),
    KB("kb_pause", "Pause", RB_PLUS),
    KB("kb_vboo", "Virtual Boo", RB_MINUS),
    KB("kb_dleft", "D-Pad Left", RB_LEFT),
    KB("kb_dup", "D-Pad Up", RB_UP),
    KB("kb_dright", "D-Pad Right", RB_RIGHT),
    KB("kb_ddown", "D-Pad Down", RB_DOWN),
    KB("kb_move_u", "Move Up", 17),
    KB("kb_move_d", "Move Down", 19),
    KB("kb_move_l", "Move Left", 16),
    KB("kb_move_r", "Move Right", 18),
    KB("kb_walk", "Walk", 24),
    KB("kb_cam_u", "Camera Up", 21),
    KB("kb_cam_d", "Camera Down", 23),
    KB("kb_cam_l", "Camera Left", 20),
    KB("kb_cam_r", "Camera Right", 22),
};
#define NROW ((int)(sizeof k_rows / sizeof k_rows[0]))

static SRWLOCK g_lock = SRWLOCK_INIT;
static volatile LONG g_work, g_job;                        /* work: the picture's size is to be made again */
static volatile LONG g_release;                            /* a bit per npad id: that player still holds what closed a screen */
static int g_cur[NROW], g_start[NROW], g_locked[NROW], g_env_set[NROW], g_inited;      /* start: an A_SCALE row's value when the pages last closed */
static char g_raw[NROW][32];                               /* a value of the file that is none of the row's: shown as it is */
static unsigned g_ver;
static volatile LONG g_rows_key = -1;                      /* the key row that waits for a key; the pad's thread reads it (pcmenu_gate) */
static int g_cap_armed; static ULONGLONG g_cap_t;          /* it was let go since the press; the press */
static int g_fam, g_letter;                                /* the button names */
static int g_kb[25];                                       /* the keys (first | second << 8) */
static uint8_t g_b[16]; static int g_b_on;                 /* the buttons; on: not the game's own layout */
/* the environment as the program started */
__attribute__((constructor)) static void pcmenu_env(void) {
    for (int i = 0; i < NROW; i++) g_env_set[i] = k_rows[i].env && getenv(k_rows[i].env) != NULL;
}
static int row_count(int i) { if (k_rows[i].apply == A_BIND) return 16; int n = 0; while (n < ROW_VALUES && k_rows[i].val[n]) n++; return n; }
static int find_val(int i, const char *v) {
    for (int k = 0; k < row_count(i); k++) {
        if (!_stricmp(k_rows[i].val[k], v)) return k;
        char *e; double a = strtod(v, &e), b = atof(k_rows[i].val[k]);       /* numbers: 1 = 1.0, 0.50 = 0.5 */
        if (e != v && !*e && strspn(k_rows[i].val[k], "+-.0123456789") == strlen(k_rows[i].val[k]) && fabs(a - b) < 1e-6) return k;
    }
    return -1;
}
static void binds_show(void) {
    for (int i = 0; i < NROW; i++) if (k_rows[i].apply == A_BIND) g_cur[i] = g_b[k_rows[i].slot];
}
static void kb_show(void) {                                /* the keys and the mouse from controllers.ini as it is now */
    float sens = 1; int inv = 0;
    char sv[16];
    nnpad_mouse_cfg(&sens, &inv);
    snprintf(sv, sizeof sv, "%.4g", sens);
    for (int k = 0; k < 25; k++) g_kb[k] = nnpad_kb_vk(k);
    for (int i = 0; i < NROW; i++) {
        if (k_rows[i].apply == A_KB) g_cur[i] = g_kb[k_rows[i].slot];
        else if (k_rows[i].apply == A_MOUSE_SENS && (g_cur[i] = find_val(i, sv)) < 0) snprintf(g_raw[i], sizeof g_raw[i], "%s \xC3\x97", sv);
    }
}
static void binds_load(void) {
    g_b_on = nnpad_bind_get(g_b) && rb_valid(g_b);
    if (!g_b_on) rb_default(g_b);
    binds_show();
    kb_show();
}
static void rows_init(void) {                              /* the first opening: the file's values = what runs */
    static const char *const window[3] = {"windowed", "borderless", "fullscreen"};
    char v[64];
    for (int i = 0; i < NROW; i++) {
        const Row *r = &k_rows[i];
        if (r->apply >= A_MOUSE_SENS) continue;            /* (binds_load) */
        if (r->apply == A_WINDOW) snprintf(v, sizeof v, "%s", window[gfx_options()->window_mode]);      /* what runs: Big Picture's borderless included (gfx_options.c) */
        else if (r->apply == A_DEADZONE) snprintf(v, sizeof v, "%s", nnpad_deadzone_setting());
        else if (r->apply == A_INV_CAM_X) snprintf(v, sizeof v, "%s", nnpad_invert_camera_x_setting());
        else if (r->apply == A_INV_CAM_Y) snprintf(v, sizeof v, "%s", nnpad_invert_camera_y_setting());
        else if (r->apply == A_QUIT || !gfx_ini_get(r->key, v, sizeof v)) snprintf(v, sizeof v, "%s", r->dflt);
        if ((g_cur[i] = find_val(i, v)) < 0) snprintf(g_raw[i], sizeof g_raw[i], "%s", v);
        g_start[i] = g_cur[i];
        g_locked[i] = g_env_set[i];
    }
    g_inited = 1;
}

/* ---------------------------------------------------------------- drawing (BGRA, on the CPU) */
static stbtt_fontinfo g_f_head, g_f_ui;                    /* Russo One, M PLUS Rounded 1c */
static uint8_t *g_px;                                      /* what is shown, but a covering screen */
static int g_pw, g_ph, g_rect[4], g_for_w, g_for_h;
static unsigned g_drawn_ver = ~0u, g_gen;
typedef struct { uint8_t b, g, r; } Rgb;
static const Rgb C_EDGE = {0xb0, 0xb0, 0xb0}, C_ROW = {0x5a, 0x5a, 0x5a}, C_PALE = {0xc8, 0xc8, 0xc8}, C_YELLOW = {0x5c, 0xe5, 0xff}, C_WHITE = {255, 255, 255}, C_DARK = {0x26, 0x26, 0x26};
const unsigned char *pcmenu_font(void) { return k_font_ui; }
static int fonts_init(void) {
    return stbtt_InitFont(&g_f_head, k_font_head, stbtt_GetFontOffsetForIndex(k_font_head, 0)) &&
           stbtt_InitFont(&g_f_ui, k_font_ui, stbtt_GetFontOffsetForIndex(k_font_ui, 0));
}
static void put(int x, int y, Rgb c, float a) {
    if (x < 0 || y < 0 || x >= g_pw || y >= g_ph || a <= 0) return;
    uint8_t *p = g_px + ((size_t)y * g_pw + x) * 4;
    if (a >= 1) { p[0] = c.b; p[1] = c.g; p[2] = c.r; p[3] = 255; return; }
    p[0] = (uint8_t)(p[0] + (c.b - p[0]) * a); p[1] = (uint8_t)(p[1] + (c.g - p[1]) * a); p[2] = (uint8_t)(p[2] + (c.r - p[2]) * a);
}
static void rect(int x, int y, int w, int h, Rgb c, float a) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) put(i, j, c, a); }
static void frame(int x, int y, int w, int h, int t, Rgb c) {      /* a border t thick, inside the box */
    rect(x, y, w, t, c, 1); rect(x, y + h - t, w, t, c, 1); rect(x, y + t, t, h - 2 * t, c, 1); rect(x + w - t, y + t, t, h - 2 * t, c, 1);
}
/* ---- text ---- */
static int utf8(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    int c = *p++;
    if (c >= 0xF0) { c = (c & 7) << 18 | (p[0] & 63) << 12 | (p[1] & 63) << 6 | (p[2] & 63); p += 3; }
    else if (c >= 0xE0) { c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63); p += 2; }
    else if (c >= 0xC0) { c = (c & 31) << 6 | (p[0] & 63); p += 1; }
    *s = (const char *)p;
    return c;
}
static float text_w(const stbtt_fontinfo *f, const char *s, float px) {
    float sc = stbtt_ScaleForPixelHeight(f, px), w = 0;
    int prev = 0, adv, lsb;
    while (*s) { int c = utf8(&s); if (prev) w += sc * stbtt_GetCodepointKernAdvance(f, prev, c); stbtt_GetCodepointHMetrics(f, c, &adv, &lsb); w += adv * sc; prev = c; }
    return w;
}
static void text(const stbtt_fontinfo *f, float x, int base, const char *s, float px, Rgb col) {
    static uint8_t buf[256 * 256];
    float sc = stbtt_ScaleForPixelHeight(f, px);
    int prev = 0, adv, lsb;
    while (*s) {
        int c = utf8(&s), x0, y0, x1, y1;
        if (prev) x += sc * stbtt_GetCodepointKernAdvance(f, prev, c);
        float fx = x - floorf(x);
        stbtt_GetCodepointBitmapBoxSubpixel(f, c, sc, sc, fx, 0, &x0, &y0, &x1, &y1);
        int w = x1 - x0, h = y1 - y0;
        if (w > 0 && h > 0 && w <= 256 && h <= 256) {
            stbtt_MakeCodepointBitmapSubpixel(f, buf, w, h, w, sc, sc, fx, 0, c);
            for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) if (buf[j * w + i]) put((int)floorf(x) + x0 + i, base + y0 + j, col, buf[j * w + i] / 255.0f);
        }
        stbtt_GetCodepointHMetrics(f, c, &adv, &lsb);
        x += adv * sc;
        prev = c;
    }
}
static const char *pad_name(int b) {                       /* the button on a pad of the family in use: by position, its Pro name's place */
    static const char *const sw[16] = {"A", "B", "X", "Y", "Left stick press", "Right stick press", "L", "R", "ZL", "ZR", "Plus", "Minus", "D-pad left", "D-pad up", "D-pad right", "D-pad down"};
    static const char *const face[2][2][4] = {{{"Circle", "Cross", "Triangle", "Square"}, {"Cross", "Circle", "Square", "Triangle"}}, {{"B", "A", "Y", "X"}, {"A", "B", "X", "Y"}}};
    static const char *const ps[6] = {"L1", "R1", "L2", "R2", "Options", "Create"}, *const xb[6] = {"LB", "RB", "LT", "RT", "Menu", "View"};
    if (g_fam != 2 && g_fam != 3) return sw[b];
    if (b < 4) return face[g_fam == 3][g_letter][b];
    if (b >= 6 && b <= 11) return (g_fam == 3 ? xb : ps)[b - 6];
    return sw[b];
}
static const char *kb_vk_label(int vk, char *out, size_t cap) {      /* a key's name */
    vk &= 0xff;
    if (!vk) { snprintf(out, cap, "\xE2\x80\x94"); return out; }      /* (unbound: a dash apart from the '-' key) */
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { snprintf(out, cap, "%c", vk); return out; }
    switch (vk) {
    case VK_LBUTTON:  snprintf(out, cap, "Mouse 1"); return out;
    case VK_RBUTTON:  snprintf(out, cap, "Mouse 2"); return out;
    case VK_MBUTTON:  snprintf(out, cap, "Mouse 3"); return out;
    case VK_XBUTTON1: snprintf(out, cap, "Mouse 4"); return out;
    case VK_XBUTTON2: snprintf(out, cap, "Mouse 5"); return out;
    case VK_LEFT:     snprintf(out, cap, "Left"); return out;
    case VK_UP:       snprintf(out, cap, "Up"); return out;
    case VK_RIGHT:    snprintf(out, cap, "Right"); return out;
    case VK_DOWN:     snprintf(out, cap, "Down"); return out;
    case VK_RETURN:   snprintf(out, cap, "Enter"); return out;
    case VK_BACK:     snprintf(out, cap, "Backspace"); return out;
    case VK_SPACE:    snprintf(out, cap, "Space"); return out;
    case VK_TAB:      snprintf(out, cap, "Tab"); return out;
    case VK_ESCAPE:   snprintf(out, cap, "Esc"); return out;
    case VK_SHIFT:    snprintf(out, cap, "Shift"); return out;
    case VK_CONTROL:  snprintf(out, cap, "Ctrl"); return out;
    case VK_MENU:     snprintf(out, cap, "Alt"); return out;
    case VK_LSHIFT:   snprintf(out, cap, "LShift"); return out;
    case VK_RSHIFT:   snprintf(out, cap, "RShift"); return out;
    case VK_LCONTROL: snprintf(out, cap, "LCtrl"); return out;
    case VK_RCONTROL: snprintf(out, cap, "RCtrl"); return out;
    case VK_LMENU:    snprintf(out, cap, "LAlt"); return out;
    case VK_RMENU:    snprintf(out, cap, "RAlt"); return out;
    case 0x14:        snprintf(out, cap, "Caps"); return out;
    case 0x21:        snprintf(out, cap, "PgUp"); return out;
    case 0x22:        snprintf(out, cap, "PgDn"); return out;
    case 0x23:        snprintf(out, cap, "End"); return out;
    case 0x24:        snprintf(out, cap, "Home"); return out;
    case 0x2D:        snprintf(out, cap, "Ins"); return out;
    case 0x2E:        snprintf(out, cap, "Del"); return out;
    case 0x6A:        snprintf(out, cap, "Num *"); return out;
    case 0x6B:        snprintf(out, cap, "Num +"); return out;
    case 0x6D:        snprintf(out, cap, "Num -"); return out;
    case 0x6E:        snprintf(out, cap, "Num ."); return out;
    case 0x6F:        snprintf(out, cap, "Num /"); return out;
    case 0xBA:        snprintf(out, cap, ";"); return out;
    case 0xBB:        snprintf(out, cap, "="); return out;
    case 0xBC:        snprintf(out, cap, ","); return out;
    case 0xBD:        snprintf(out, cap, "-"); return out;
    case 0xBE:        snprintf(out, cap, "."); return out;
    case 0xBF:        snprintf(out, cap, "/"); return out;
    case 0xC0:        snprintf(out, cap, "`"); return out;
    case 0xDB:        snprintf(out, cap, "["); return out;
    case 0xDC:        snprintf(out, cap, "\\"); return out;
    case 0xDD:        snprintf(out, cap, "]"); return out;
    case 0xDE:        snprintf(out, cap, "'"); return out;
    default:
        if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD0 + 9) { snprintf(out, cap, "Num %d", vk - VK_NUMPAD0); return out; }
        if (vk >= VK_F1 && vk <= VK_F1 + 11) { snprintf(out, cap, "F%d", vk - VK_F1 + 1); return out; }
        snprintf(out, cap, "0x%02X", vk);
        return out;
    }
}
static const char *val_name(int i) {
    if (k_rows[i].apply == A_BIND) return pad_name(g_cur[i]);
    if (g_cur[i] >= 0 && !strcmp(k_rows[i].key, "resolution_scale")) {      /* issue 142: the picture's height (handheld: 720p scenes) */
        static char b[32];
        float sc = !strcmp(k_rows[i].val[g_cur[i]], "display") ? rs_display_scale() : (float)atof(k_rows[i].val[g_cur[i]]);
        snprintf(b, sizeof b, "%s (%dp)", k_rows[i].name[g_cur[i]], (int)(sc * (gfx_options()->handheld ? 720 : 1080) + 0.5));
        return b;
    }
    if (g_cur[i] >= 0 && !strcmp(k_rows[i].key, "upscaler_preset") && gfx_options()->upscaler_provider) {      /* the height the scene is drawn at, upscaled to the Resolution row's */
        static char b[48];
        snprintf(b, sizeof b, "%s (%dp)", k_rows[i].name[g_cur[i]], (int)((gfx_options()->scale_display ? rs_display_scale() : gfx_options()->scale) * (gfx_options()->handheld ? 720 : 1080) / hl_preset_ratio(g_cur[i]) + 0.5));
        return b;
    }
    return g_cur[i] >= 0 ? k_rows[i].name[g_cur[i]] : g_raw[i];
}
static void alloc_panel(int pw, int ph) {
    if (pw * ph != g_pw * g_ph) { free(g_px); g_px = malloc((size_t)pw * ph * 4); }
    g_pw = pw; g_ph = ph;
}
static float scale_of(int W, int H) { float s = (float)W / 1280.0f < (float)H / 720.0f ? (float)W / 1280.0f : (float)H / 720.0f; return s < 0.45f ? 0.45f : s; }
static int border_of(float s) { int t = (int)(3 * s); return t < 1 ? 1 : t; }

/* The first-start screen (nvn_vk_draw.c prep_first_hold): the game is held at its first frame while every shader is prepared; the
 * render thread sets the numbers here about ten times a second. games/lm3/runtime/port_screens.c paints it. */
void shaders_screen_paint(uint8_t *bgra, int w, int h, int percent, int seconds);
void shaders_screen_end(void);
static struct { int on, pct, eta; } g_prep;
static void draw_prep(int W, int H) {
    alloc_panel(W, H);
    if (!g_px) return;
    g_rect[0] = 0; g_rect[1] = 0; g_rect[2] = W; g_rect[3] = H;
    shaders_screen_paint(g_px, W, H, g_prep.pct, g_prep.eta);
}
/* [lm3] A list shown over the running game (kind 2), for a game's debug menu (games/lm3/runtime/debug_menu.c): a title, the
 * rows around the chosen one, a hint line. Opaque, at the top left; the game is not held and takes its own input.
 * n < 0 hides it. Drawn again only when what it shows changed. */
#define DBG_ROWS 18
static struct { int on, n, sel; char title[64], foot[128], row[DBG_ROWS][72]; } g_dbg;
void pcmenu_debug_list(const char *title, const char *const *rows, int n, int sel, const char *foot) {
    static typeof(g_dbg) d;                                /* static (under the lock): every byte compared */
    AcquireSRWLockExclusive(&g_lock);
    memset(&d, 0, sizeof d);
    if (n >= 0) {
        int first = sel - DBG_ROWS / 2 < 0 || n <= DBG_ROWS ? 0 : sel - DBG_ROWS / 2 > n - DBG_ROWS ? n - DBG_ROWS : sel - DBG_ROWS / 2;
        d.on = 1; d.n = n < DBG_ROWS ? n : DBG_ROWS; d.sel = sel - first;
        snprintf(d.title, sizeof d.title, "%s", title); snprintf(d.foot, sizeof d.foot, "%s", foot ? foot : "");
        for (int i = 0; i < d.n; i++) snprintf(d.row[i], sizeof d.row[i], "%s", rows[first + i]);
    }
    if (d.on && !g_f_ui.data && !fonts_init()) d.on = 0;
    if (memcmp(&d, &g_dbg, sizeof d)) { g_dbg = d; g_ver++; }
    ReleaseSRWLockExclusive(&g_lock);
}
static void draw_debug(int W, int H) {
    float s = scale_of(W, H), px = 17 * s;
    int rh = (int)(26 * s), pad = (int)(12 * s), w = (int)(470 * s), h = rh * (g_dbg.n + 2) + 2 * pad, bt = border_of(s);
    for (int i = -2; i < g_dbg.n; i++) {                   /* as wide as its widest line */
        int tw = (int)text_w(i == -2 ? &g_f_head : &g_f_ui, i == -2 ? g_dbg.title : i == -1 ? g_dbg.foot : g_dbg.row[i], i == -1 ? 14 * s : px) + 2 * pad;
        if (tw > w) w = tw < W - 2 * pad ? tw : W - 2 * pad;
    }
    if (h > H - 2 * pad) h = H - 2 * pad;
    alloc_panel(w, h);
    if (!g_px) return;
    g_rect[0] = pad; g_rect[1] = pad; g_rect[2] = w; g_rect[3] = h;
    rect(0, 0, w, h, C_DARK, 1); frame(0, 0, w, h, bt, C_EDGE);
    text(&g_f_head, (float)pad, pad + (int)(rh * 0.72f), g_dbg.title, px, C_YELLOW);
    for (int i = 0; i < g_dbg.n; i++) {
        int y = pad + rh * (i + 1);
        if (i == g_dbg.sel) rect(bt, y, w - 2 * bt, rh, C_ROW, 1);
        text(&g_f_ui, (float)pad, y + (int)(rh * 0.72f), g_dbg.row[i], px, C_WHITE);
    }
    text(&g_f_ui, (float)pad, pad + rh * (g_dbg.n + 1) + (int)(rh * 0.72f), g_dbg.foot, 14 * s, C_PALE);
}
/* The performance overlay (frame_time_overlay = on): display.c's last second at the top right, over the running game as
 * the debug list is (kind 2), which is shown instead of it while it is on. Drawn again only when its text changed. */
static char g_perf[48];
void pcmenu_perf(int fps, double ms, int fg) {      /* fg: frame generation's pictures in that second (0: off) */
    char t[sizeof g_perf];
    if (fg > 0) snprintf(t, sizeof t, "%d(%d) fps  %.1f ms", fps + fg, fps, ms);      /* on screen (the game's own), the game's frame time: "120(60) fps  16.7 ms" */
    else snprintf(t, sizeof t, "%d fps  %.1f ms", fps, ms);
    AcquireSRWLockExclusive(&g_lock);
    if (strcmp(t, g_perf) && (g_f_head.data || fonts_init())) { strcpy(g_perf, t); g_ver++; }
    ReleaseSRWLockExclusive(&g_lock);
}
static int perf_on(void) { return g_perf[0] && gfx_options()->overlay; }
/* [hotelluigi] issue 189: a short note in the overlay's place for NOTE_MS, with or without the overlay (what the F6 key
 * switched ray tracing to: until then only the window's title said it, which a fullscreen window does not show). */
#define NOTE_MS 4000
static char g_note[80]; static ULONGLONG g_note_until;
void pcmenu_note(const char *t) {
    AcquireSRWLockExclusive(&g_lock);
    if (g_f_head.data || fonts_init()) { snprintf(g_note, sizeof g_note, "%s", t); g_note_until = GetTickCount64() + NOTE_MS; g_ver++; }
    ReleaseSRWLockExclusive(&g_lock);
}
static int note_on(void) { return g_note[0] && GetTickCount64() < g_note_until; }
static void draw_perf(int W, int H) {
    float s = scale_of(W, H), px = 17 * s;
    char t[sizeof g_perf + sizeof g_note + 4];
    snprintf(t, sizeof t, "%s%s%s", perf_on() ? g_perf : "", perf_on() && note_on() ? "  |  " : "", note_on() ? g_note : "");
    int pad = (int)(8 * s), w = (int)text_w(&g_f_head, t, px) + 2 * pad, h = (int)(26 * s);
    alloc_panel(w, h);
    if (!g_px) return;
    g_rect[0] = W - w - pad; g_rect[1] = pad; g_rect[2] = w; g_rect[3] = h;
    rect(0, 0, w, h, C_DARK, 1);
    text(&g_f_head, (float)pad, (int)(h * 0.72f), t, px, C_YELLOW);
}
/* the render thread (nvn_vk_draw.c): the first-start screen's numbers */
void pcmenu_prep_show(int pct, int eta) {
    AcquireSRWLockExclusive(&g_lock);
    g_prep.on = 1; g_prep.pct = pct; g_prep.eta = eta;
    g_ver++;                                               /* its background moves */
    ReleaseSRWLockExclusive(&g_lock);
}
void pcmenu_prep_hide(void) {
    AcquireSRWLockExclusive(&g_lock);
    g_prep.on = 0; g_ver++;
    shaders_screen_end();
    ReleaseSRWLockExclusive(&g_lock);
}

/* render thread (nvn_vk_pcmenu.c): what is shown at this window size, drawn again when something changed */
static struct { volatile LONG on; int w, h, pw, ph; uint8_t *px; } g_cover;      /* a screen of the game's own drawn elsewhere (guide.c): the size it is to have, and its picture */
enum { COVER = 1, OVERLAY, FIRST_START };
int pcmenu_kind(void) { return g_cover.on ? COVER : g_prep.on ? FIRST_START : g_dbg.on || perf_on() || note_on() ? OVERLAY : 0; }      /* what is shown; as nvn_vk_pcmenu.c */
int pcmenu_panel_size(int W, int H, int r[4], unsigned *gen) {
    static int drawn_what = -1;
    int kind = pcmenu_kind(), what = kind | g_dbg.on << 2 | note_on() << 3 | perf_on() << 4;      /* what the overlay's box holds too: a note's time runs out */
    if (!kind) return 0;
    AcquireSRWLockExclusive(&g_lock);
    if (kind == COVER) {
        int ready = g_cover.px && g_cover.pw == W && g_cover.ph == H;
        g_cover.w = W; g_cover.h = H;
        r[0] = r[1] = 0; r[2] = W; r[3] = H; *gen = g_gen;
        ReleaseSRWLockExclusive(&g_lock);
        return ready;
    }
    if (g_drawn_ver != g_ver || g_for_w != W || g_for_h != H || drawn_what != what) {
        if (kind == FIRST_START) draw_prep(W, H); else if (g_dbg.on) draw_debug(W, H); else draw_perf(W, H);
        g_drawn_ver = g_ver; g_for_w = W; g_for_h = H; drawn_what = what; g_gen++;
    }
    memcpy(r, g_rect, sizeof g_rect); *gen = g_gen;
    ReleaseSRWLockExclusive(&g_lock);
    return g_px != NULL;
}
void pcmenu_panel_read(void *dst, int w, int h) {
    AcquireSRWLockExclusive(&g_lock);
    if (g_cover.on) { if (g_cover.px && w == g_cover.pw && h == g_cover.ph) memcpy(dst, g_cover.px, (size_t)w * h * 4); }
    else if (g_px && w == g_pw && h == g_ph) memcpy(dst, g_px, (size_t)w * h * 4);
    ReleaseSRWLockExclusive(&g_lock);
}
/* A screen that covers the game while it is held: begin holds the game, size is what to draw (0: not known yet), show takes
 * the picture (BGRA) and has it presented, end lets the game go on. For one thread that is not the game's. */
int pcmenu_cover_begin(void) {
    if (InterlockedExchange(&g_cover.on, 1)) return 0;
    display_mouse_want(0);
    display_mouse_wheel_take();
    InterlockedExchange(&g_guest_frozen, 1);
    return 1;
}
static void cover_post(void) { if (!InterlockedExchange(&g_job, 1) && !nvn_front_post_pcmenu()) InterlockedExchange(&g_job, 0); }
int pcmenu_cover_size(int *w, int *h) {
    AcquireSRWLockExclusive(&g_lock);
    *w = g_cover.w; *h = g_cover.h;
    ReleaseSRWLockExclusive(&g_lock);
    if (!*w) cover_post();
    return *w > 0;
}
void pcmenu_cover_show(const uint8_t *bgra, int w, int h, int changed) {
    if (changed) {
        AcquireSRWLockExclusive(&g_lock);
        if (w * h != g_cover.pw * g_cover.ph) { free(g_cover.px); g_cover.px = malloc((size_t)w * h * 4); }
        g_cover.pw = w; g_cover.ph = h; g_gen++;
        memcpy(g_cover.px, bgra, (size_t)w * h * 4);
        ReleaseSRWLockExclusive(&g_lock);
    }
    cover_post();
}
void pcmenu_cover_end(void) {
    float sens; int inv;
    InterlockedExchange(&g_release, 0xff);
    AcquireSRWLockExclusive(&g_lock);
    InterlockedExchange(&g_cover.on, 0);
    free(g_cover.px); g_cover.px = NULL;
    g_cover.w = g_cover.h = g_cover.pw = g_cover.ph = 0;
    g_gen++;
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedExchange(&g_guest_frozen, 0);
    if (nnpad_mouse_cfg(&sens, &inv)) display_mouse_want(1);
}
int pcmenu_take_work(void) { InterlockedExchange(&g_job, 0); return (int)InterlockedExchange(&g_work, 0); }

/* ---------------------------------------------------------------- changes */
/* the first key of an action. Another action that had the key gets this one's old key in its place and keeps its second key; the
 * action's own second key: the two change places */
static void kb_assign(int slot, int vk) {
    int old = g_kb[slot] & 0xff, second = g_kb[slot] >> 8 & 0xff;
    char lb[24];
    if (old == vk) return;
    for (int j = 0; j < 25 && second != vk; j++) {
        if (j == slot) continue;
        int first = g_kb[j] & 0xff, other = g_kb[j] >> 8 & 0xff;
        if (first == vk) nnpad_kb_set(j, old && old != other ? old | other << 8 : other);
        else if (other == vk) { int rep = old != first ? old : 0; nnpad_kb_set(j, first ? first | rep << 8 : rep); }
    }
    if (!nnpad_kb_set(slot, vk | (second == vk ? old : second) << 8)) return;
    kb_show();
    printf("pcmenu: kb[%d] = %s\n", slot, kb_vk_label(vk, lb, sizeof lb));
}
static void set_value(int i, int k) {                    /* value k of row i: written, and applied */
    const Row *r = &k_rows[i];
    int ok;
    if (g_locked[i] || k < 0 || k >= row_count(i) || (k == g_cur[i] && (r->apply != A_BIND || g_b_on))) return;
    if (r->apply == A_BIND) {
        uint8_t next[16];
        memcpy(next, g_b, 16);
        rb_swap(next, r->slot, (uint8_t)k);
        int is_def = rb_is_default(next);
        if (!nnpad_bind_set(is_def ? NULL : next)) return;
        memcpy(g_b, next, 16);
        g_b_on = !is_def;
        binds_show();
        printf("pcmenu: %s = %s\n", r->key, pad_name(k));
        return;
    }
    if (r->apply == A_DEADZONE) ok = nnpad_deadzone_set(r->val[k]);
    else if (r->apply == A_INV_CAM_X) ok = nnpad_invert_camera_x_set(r->val[k]);
    else if (r->apply == A_INV_CAM_Y) ok = nnpad_invert_camera_y_set(r->val[k]);
    else if (r->apply == A_MOUSE_SENS) ok = nnpad_mouse_sens_set(r->val[k]);
    else ok = gfx_option_set(r->key, r->val[k]);
    if (!ok) return;
    g_cur[i] = k;
    if (r->apply == A_RATE) { display_frame_rate_apply(); lm3_frame_rate_apply(); }
    else if (r->apply == A_WINDOW) display_window_apply();
    else if (r->apply == A_ONLINE) mp_options_changed();
    printf("pcmenu: %s = %s%s\n", r->key, r->val[k], r->apply == A_SCALE ? " (when the pages close)" : "");
}
/* a value's first two numbers (1.4; 1366x768; 16:10); 0 when it starts with none (auto, game) */
static int numbers2(const char *s, double *a, double *b) {
    char *e; *a = strtod(s, &e); *b = e != s && *e ? strtod(e + 1, NULL) : 0;
    return e != s;
}
static int before2(double a0, double a1, double b0, double b1) { return a0 < b0 || (a0 == b0 && a1 < b1); }
/* from a value not in the list (another version's, or the file edited by hand): the nearest one that way by its numbers
 * (1.4 -> 1.2 or 1.6, 16:10 -> 16:9 on the left); none that way: -1 (stays), in a row of words an end */
static int nearest(int i, int dir) {
    double v0, v1, o0, o1, b0 = 0, b1 = 0;
    int n = row_count(i), best = -1, num = numbers2(g_raw[i], &v0, &v1), any = 0;      /* any: a row of numbers */
    for (int k = 0; k < n && num ; k++) {
        if (!numbers2(k_rows[i].val[k], &o0, &o1)) continue;
        any = 1;
        if ((dir > 0 ? before2(v0, v1, o0, o1) : before2(o0, o1, v0, v1)) &&
            (best < 0 || (dir > 0 ? before2(o0, o1, b0, b1) : before2(b0, b1, o0, o1)))) { best = k; b0 = o0; b1 = o1; }
    }
    return best >= 0 ? best : !any ? (dir > 0 ? 0 : n - 1) : -1;
}
static int next_value(int i, int dir) {                   /* the value beside it that this GPU runs; none: -1 */
    int n = row_count(i), k = g_cur[i] < 0 ? nearest(i, dir) : g_cur[i] + dir;
    if (k_rows[i].apply == A_BIND) return (k + n) % n;     /* the buttons go round */
    while (k >= 0 && k < n && !hl_option_runs(k_rows[i].key, k_rows[i].val[k], nvn_vk_gpu_vendor())) k += dir;
    return k < n ? k : -1;
}

/* ---------------------------------------------------------------- pcmenu_rows.h: the thread of the game's pages calls these */
void pcmenu_mouse_at(int *x, int *y, int *down) {          /* window pixels; -1 = not over the window */
    *x = *y = -1;
    *down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
#ifdef _WIN32
    POINT p; HWND h = GetForegroundWindow(); DWORD pid = 0;
    if (h) GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) { *down = 0; return; }       /* another program in front: its pointer and clicks are not ours (as nnhid.c's keyboard_ours) */
    if (GetCursorPos(&p) && ScreenToClient(h, &p)) { *x = p.x; *y = p.y; }
#else
    { extern int display_mouse_pixels(int *x, int *y); display_mouse_pixels(x, y); }
#endif
}
void pcmenu_rows_open(void) {
    AcquireSRWLockExclusive(&g_lock);
    if (!g_inited) rows_init();
    g_fam = nnpad_button_prompts();
    g_letter = nnpad_prompts_by_letter();
    binds_load();
    ReleaseSRWLockExclusive(&g_lock);
}
void pcmenu_rows_close(void) {
    int scale = 0;
    AcquireSRWLockExclusive(&g_lock);
    for (int i = 0; i < NROW; i++) if (k_rows[i].apply == A_SCALE && g_start[i] != g_cur[i]) { g_start[i] = g_cur[i]; scale = 1; }
    ReleaseSRWLockExclusive(&g_lock);
    if (scale) { InterlockedExchange(&g_work, 1); nvn_front_post_pcmenu(); }
}
/* the key a row waits for, first held or not; 1: still waiting, and the game gets no input */
static int rows_key_read(void) {
    LONG i = g_rows_key;
    if (i < 0) return 0;
    int vk = nnhid_menu_any_vk(), esc = nnhid_menu_key(VK_ESCAPE);
    AcquireSRWLockExclusive(&g_lock);
    g_cap_armed |= !vk;
    int end = esc || GetTickCount64() - g_cap_t > 8000 || (g_cap_armed && vk);
    if (end && !esc && g_cap_armed && vk) kb_assign(k_rows[i].slot, vk);
    ReleaseSRWLockExclusive(&g_lock);
    if (end) { InterlockedExchange(&g_release, 0xFF); InterlockedExchange(&g_rows_key, -1); }
    return 1;
}
int pcmenu_row_waits(int i) { return g_rows_key == i; }
void pcmenu_row_press(int i) {
    int a = k_rows[i].apply;
    AcquireSRWLockExclusive(&g_lock);
    if (a == A_KB) { g_cap_t = GetTickCount64(); g_cap_armed = 0; InterlockedExchange(&g_rows_key, i); }
    else if (a == A_PRESET && nnpad_bind_set(NULL)) { g_b_on = 0; rb_default(g_b); binds_show(); }
    else if (a == A_KB_RESET && nnpad_kb_reset()) kb_show();
    ReleaseSRWLockExclusive(&g_lock);
    if (a == A_QUIT) { printf("pcmenu: Quit to desktop chosen\n"); display_quit(); }
}
const char *pcmenu_row_label(int i) { return k_rows[i].label; }
int pcmenu_row(const char *key) { for (int i = 0; i < NROW; i++) if (!strcmp(k_rows[i].key, key)) return i; return -1; }
int pcmenu_row_at(int i) { return g_cur[i]; }
int pcmenu_row_next(int i, int dir) { return g_locked[i] ? -1 : next_value(i, dir); }
void pcmenu_row_set(int i, int k) {
    AcquireSRWLockExclusive(&g_lock);
    set_value(i, k);
    ReleaseSRWLockExclusive(&g_lock);
}
const char *pcmenu_row_name(int i) {
    static char b[24];
    return k_rows[i].apply == A_KB ? kb_vk_label(g_cur[i] & 0xff, b, sizeof b) : val_name(i);
}
int pcmenu_row_height(int i) {
    const char *v = g_cur[i] >= 0 ? k_rows[i].val[g_cur[i]] : g_raw[i];
    return (int)((!strcmp(v, "display") ? rs_display_scale() : (float)atof(v)) * (gfx_options()->handheld ? 720 : 1080) + 0.5f);
}
/* nnhid.c, at every pad state the game reads: 1 = the game gets an idle pad */
int pcmenu_gate(uint32_t id, uint64_t buttons) {
    LONG bit = id < 8 ? 1L << id : 0, o;
    if (g_cover.on || (id == 0 ? rows_key_read() : g_rows_key >= 0)) return 1;
    if (id == 0) {
        {   static int p6 = 1; int f6 = nnhid_menu_key(VK_F1 + 5);      /* [hotelluigi] F6: nvn_vk_rt.c's switch. Read here: the keys are the pad thread's (nnhid.c's scripts and recorder are not for two threads) */
            if (f6 && !p6) InterlockedIncrement(&pcmenu_rt_key);
            p6 = f6; }
        {   static const int ek[] = {VK_F1 + 6, 0x68, 0x62, 0x64, 0x66, 0x69, 0x63, 0x6B, 0x6D, 0x6A, 0x6F, 0x60, 0x6E, 0x65, 0x67, 0x61, 0x21, 0x22};      /* [hotelluigi] F7, numpad 8 2 4 6 9 3 + - * / 0 . 5 7 1, PgUp, PgDn */
            LONG held = 0;
            for (int i = 0; i < (int)(sizeof ek / sizeof ek[0]); i++) if (nnhid_menu_key(ek[i])) held |= 1L << i;
            pcmenu_rt_edit = held; }
    }
    if (!(g_release & bit)) return 0;
    if (buttons) return 1;
    do o = g_release; while (InterlockedCompareExchange(&g_release, o & ~bit, o) != o);
    return 0;
}
