/* Shim of the game DLL generated WITH landing-pad resume entries (tools/hlbuild/src/lifter/eh.rs).
 * Everything of game_shim.c, plus what the exception unwinder needs from main: the resume table, and the host's
 * nro_catch_call for the functions that have a catch handler. The host finds game_eh_bind with GetProcAddress
 * (nncxxrt.c), so an exe works with either kind of DLL. */
#include "game_shim.c"
#include <stdlib.h>
#include "controls_page.c"
#include "settings_pages.c"
#include "coop_dialog.c"
#include "ss_timer.h"
#include "pc_texts.h"

typedef struct { uint64_t lp; void (*fn)(Ctx *, uint64_t); } NroResume;
extern const NroResume resume_table_main[];
extern const int resume_count_main;

static void (*host_catch_call)(Ctx *, void (*)(Ctx *, uint64_t));
void nro_catch_call(Ctx *c, void (*body)(Ctx *, uint64_t)) { host_catch_call(c, body); }

__declspec(dllexport) void game_eh_bind(void (*catch_call)(Ctx *, void (*)(Ctx *, uint64_t)), const NroResume **table, int *count) {
    host_catch_call = catch_call;
    *table = resume_table_main;
    *count = resume_count_main;
}

/* Host versions of game functions go here: the lifter sends the direct calls of an address listed in HOST_OVERRIDES
 * (../hlbuild/mod.rs) to h_<name>(Ctx *c), defined in this file, and so does the function table (calls through a pointer). */

/* graphics.ini aspect_ratio (the 21:9 mod, built in; RECOMPS_ASPECT from gfx_options.c): main's screen-shape function
 * (0x67be0: the screen's width / height) answers the shape asked for. The game's own function still runs: its first
 * call initialises the screen settings. The 16:9 constant the mod also patches: lm3_imports.c lm3_image_options. */
void f_7100067be0(Ctx *c);
void h_aspect(Ctx *c) {
    static float a = -1.0f;     /* whichever thread comes first sets it, each to the same value */
    f_7100067be0(c);
    if (a < 0.0f) { const char *e = getenv("RECOMPS_ASPECT"); a = e ? (float)atof(e) : 0.0f; }
    if (a > 0.0f) { c->v[0].d[0] = c->v[0].d[1] = 0; c->v[0].f[0] = a; }
}

/* graphics.ini hud = off (#118; lm3_imports.c hands it over each pad read): no health, money or map in story play.
 * The HUD object picks its state in two functions: 0xcf8f0 shows it (a level's start, the pause menu closed), 0xcf9d0
 * puts it away (the pause menu opened). In story play (the mode at *(main+0x1c69740)+0x18 is 0) both go to the state at
 * HUD+0x7d08 while the save's mbHUDUnlocked (UserProfileManager, *(main+0x19d0940), +0x3897) is not set: the HUD of the
 * prologue, before Luigi has the Poltergust. With the option off that state is chosen here, as the game does it (leave
 * the old state at [state+0x10], enter the new one at [state]); the save's flag is not touched. Menus, prompts and talk
 * are other objects and stay. ScareScraper and ScreamPark (modes 1, 2) keep their HUD.
 * game_hud_obj: the HUD last shown, for lm3_imports.c to show it again when the option changes in a level. */
__declspec(dllexport) volatile int game_hide_hud;
__declspec(dllexport) volatile uint64_t game_hud_obj;
void f_71000cf8f0(Ctx *c);
void f_71000cf9d0(Ctx *c);
static int hud_hidden(Ctx *c) {
    uint64_t hud = c->x[0], mgr = *(uint64_t *)(uintptr_t)0x71019d0940ULL, mode = *(uint64_t *)(uintptr_t)0x7101c69740ULL;
    if (!game_hide_hud || !hud || !mgr || !mode || *(uint32_t *)(uintptr_t)(mode + 0x18)) return 0;
    uint64_t st = hud + 0x7d08, cur = *(uint64_t *)(uintptr_t)(hud + 0xf0);
    if (cur == st) return 1;
    *(uint64_t *)(uintptr_t)(hud + 0xf8) = hud;
    if (cur && *(uint64_t *)(uintptr_t)cur != *(uint64_t *)(uintptr_t)st) {
        uint64_t leave = *(uint64_t *)(uintptr_t)(cur + 0x10);
        if (leave) { c->x[0] = hud; call_indirect(c, leave); }
    }
    uint64_t enter = *(uint64_t *)(uintptr_t)st;
    *(uint64_t *)(uintptr_t)(hud + 0xf0) = st;
    if (enter) { c->x[0] = *(uint64_t *)(uintptr_t)(hud + 0xf8); call_indirect(c, enter); }
    return 1;
}
void h_hud_state_a(Ctx *c) { game_hud_obj = c->x[0]; if (!hud_hidden(c)) f_71000cf8f0(c); }
void h_hud_state_b(Ctx *c) { if (!hud_hidden(c)) f_71000cf9d0(c); }

/* A part of a 2D scene takes its key: the part (x0) points to its track, and that to the key in use. game_xbox_pad: the
 * controller pictures show an Xbox pad (prompts.c). */
__declspec(dllexport) volatile int game_xbox_pad;
void f_71007f8fb0(Ctx *c);
void h_ui_key(Ctx *c) {
    uint64_t part = c->x[0];
    if (*(const uint16_t *)(uintptr_t)(part + 24) & 15) {       /* else it has none to take */
        uint64_t track = *(const uint64_t *)(uintptr_t)part;
        controls_page_key(*(UiKey **)(uintptr_t)(track + 16), game_xbox_pad);
    }
    f_71007f8fb0(c);
}

/* A language's text table is read: x0 = {its number and count, the ids and places, the texts} */
void f_7100802250(Ctx *c);
void h_text_table(Ctx *c) {
    f_7100802250(c);
    const uint64_t *table = (const uint64_t *)(uintptr_t)c->x[0];
    const uint32_t *head = (const uint32_t *)(uintptr_t)table[0];
    pc_texts_apply(head[0], head[1], (const uint32_t *)(uintptr_t)table[1], (uint16_t *)(uintptr_t)table[2]);
}

/* graphics.ini scarescraper_timer = off (#188; lm3_imports.c hands it over each pad read): the ScareScraper floor clock
 * stands still. The ScareScraper ("TeamTerror") manager S = *(main+0x1c69c60), one per floor, keeps the floor's time left
 * as a float at S+0xf4 (300 s, 120 s or 600 s by floor type, tables main+0x14810b0 / +0x14810e0). Its per-frame update
 * (main+0x6a6f90, S in x0, dt in s0; one caller) counts it down while the floor runs, only on the session's host, as
 * max(t - dt, 0), and copies ceil(t) to the whole seconds of cogNetGameRules (*(S+0x40), +0x28) when they change: that
 * moves the HUD clock, the 30 / 10 s warnings and, at 0, time-up. Here t starts the update on a whole second and gets
 * back what the countdown took, so the whole seconds never change. A clock picked up adds time only up to the start value
 * (the cap table equals the start table), and on the 300 s and 600 s floors none drop while 240 s or more are left, so
 * with the clock held they don't matter. The seconds the game would have counted go on to the floor's elapsed seconds (rules+0x2c), which time the
 * floor's scheduled events, as the game adds them at main+0x6a7468. In an online or LAN room only the host counts down and
 * the others show its seconds, so lm3_imports.c keeps the flag on the host alone (mp_is_host): its setting is the room's. */
__declspec(dllexport) volatile int game_ss_timer_off;
void f_71006a6f90(Ctx *c);
/* The game marks the rules object for sending to the other PCs when it changes the whole seconds (main+0x6a73d8..
 * 0x6a7464, inlined there): elapsed seconds added while the clock is held go out the same way, or the other PCs' copy
 * of rules+0x2c (their event schedule, the clear time) would stand still. Only on the countdown's owner, as there.
 * shortcut: rules+0x2c goes out in 11 bits, so after 2048 s held on one floor the other PCs see it wrap to 0 (their
 * schedule just waits); clamp it if hour-long held floors matter. */
static void ss_rules_dirty(uint64_t rules) {
    if (*(volatile uint8_t *)(uintptr_t)(rules + 0x18)) return;      /* already queued */
    uint64_t tab = **(uint64_t **)(uintptr_t)0x7101c69878ULL;
    uint64_t obj = rules - *(uint16_t *)(uintptr_t)(rules + 8);
    uint32_t id = *(uint32_t *)(uintptr_t)(obj + 0xc0);
    uint64_t e = tab + (uint64_t)(int64_t)(int16_t)id * 0x38;
    if (*(uint64_t *)(uintptr_t)(e + 0x30) && !(*(uint8_t *)(uintptr_t)(e + 0x38) & 1)) {
        *(uint8_t *)(uintptr_t)(e + 0x38) |= 1;
        if (*(uint64_t *)(uintptr_t)(e + 0x8)) {
            uint32_t n = *(uint32_t *)(uintptr_t)(tab + 0x38010);
            *(uint32_t *)(uintptr_t)(tab + 0x38010) = n + 1;
            (*(uint16_t **)(uintptr_t)(tab + 0x38018))[n] = (uint16_t)id;
        }
    }
    *(uint8_t *)(uintptr_t)(rules + 0x18) = 1;
}
void h_tt_update(Ctx *c) {
    static uint64_t last;
    static float carry;
    uint64_t s = c->x[0];
    float dt = c->v[0].f[0], *t = (float *)(uintptr_t)(s + 0xf4);
    if (s != last) { last = s; carry = 0.0f; }
    if (!game_ss_timer_off || !s) { f_71006a6f90(c); return; }
    float before = *t = ceilf(*t);
    f_71006a6f90(c);
    uint64_t rules = *(uint64_t *)(uintptr_t)(s + 0x40);
    if (!rules) { ss_timer_hold(t, before, dt, &carry, NULL); return; }
    uint32_t *elapsed = (uint32_t *)(uintptr_t)(rules + 0x2c), was = *elapsed;
    ss_timer_hold(t, before, dt, &carry, elapsed);
    if (*elapsed != was) ss_rules_dirty(rules);
}

/* graphics.ini scarescraper_traps = off (#188; lm3_imports.c hands it over each pad read): in a ScareScraper run with
 * one player on this PC, a trap lets go at once. The trick door, pull trap and searchable trap all wait out a release
 * time from main+0x3a65d0 (script native 3240; 15 .. 45 s at random with one console, longer with more) and a wait of
 * 0 s fires at once. The mimic chest holds its victim in state 7 until the struggle is won; native 4199
 * (main+0x207920, the chew loop's "spit now?") answers once it has left state 7, so we first take it the game's own
 * struggle-won way, SetState(comp, 8, 1) (main+0x201600, as at main+0x204f88). Players on this PC are the controller
 * count the game keeps at *(main+0x1c69740) + 0x48 (1 .. 8, set from the controller applet's answer); two or more on
 * one PC keep the traps, so a teammate frees you as usual, and lm3_imports.c clears the flag while another PC is in
 * the room. Grab animations still play. */
__declspec(dllexport) volatile int game_ss_traps_off;
static int ss_solo_traps_off(void) {
    uint64_t mode = *(const uint64_t *)(uintptr_t)0x7101c69740ULL;
    return game_ss_traps_off && *(const uint64_t *)(uintptr_t)0x7101c69c60ULL /* ScareScraper floor manager */
        && mode && *(const uint32_t *)(uintptr_t)(mode + 0x48) <= 1;
}
void f_71003a65d0(Ctx *c);
void h_trap_release_secs(Ctx *c) {
    if (ss_solo_traps_off()) { vzero(&c->v[0]); return; }
    f_71003a65d0(c);
}
void f_7100207920(Ctx *c);
void f_7100201600(Ctx *c);
void h_mimic_spit(Ctx *c) {
    uint64_t comp = c->x[0];
    if (comp && ss_solo_traps_off() && *(const uint32_t *)(uintptr_t)(comp + 0x10) == 3 /* mimic */
        && *(const uint32_t *)(uintptr_t)(comp + 0x228) == 7) {
        c->x[1] = 8; c->x[2] = 1;
        f_7100201600(c);
        c->x[0] = comp;
    }
    f_7100207920(c);
}

/* What the runtime's FSR pass (runtime/nvn_vk_fsr.c) tells the game while it runs: the scene image's size (0 = off) and
 * AMD's jitter phase count. A game that supports FSR shifts its projection by them, each frame, in a host override. */
__declspec(dllexport) volatile int game_fsr_w, game_fsr_h, game_fsr_phases;

/* Live scene render scale (runtime/nvn_vk_draw.c rs_scale / rs_apply; 0 = 1.0): read by h_taa_jitter below so the game's
 * Halton(2,3) camera jitter matches the scaled render target even across live resolution_scale changes. */
__declspec(dllexport) volatile float game_rs_sx, game_rs_sy;

/* Main 3D scene camera ring published by h_cam_update and latched per submission in runtime/nvn_gl.c queue_submit
 * (by game_cam_seq) so the render thread always reads the exact camera that drew the submitted command lists.
 * Matrices are stored transposed into column-vector row-major order to match runtime/nvn_vk_fsr.c F.c3[64]:
 * [0..15] View, [16..31] JitteredProj, [32..47] JitteredVP, [48..63] InvView. */
typedef struct { float m[64]; } GameCam;
__declspec(dllexport) GameCam game_cam_ring[16];
__declspec(dllexport) volatile uint64_t game_cam_seq;
static uint32_t g_taa_phase;

static float lm3_halton(uint32_t idx, uint32_t base) {
    float f = 1.0f, r = 0.0f;
    while (idx > 0) { f /= (float)base; r += f * (float)(idx % base); idx /= base; }
    return r;
}

/* TAA Halton(2,3) NDC jitter (0x442a40, called by camera projection 0x67b454 and TemporalAAResolve 0x443998; issues #94, #96):
 * when upscaling is active (game_fsr_w/h > 0), replace LM3's 8-phase table and fixed 1920x1080 pixel step with a 1-based
 * Halton(2,3) sequence of length game_fsr_phases scaled to game_fsr_w x game_fsr_h. Otherwise divide the game's NDC jitter
 * by the live scene render scale so it stays +-0.5 scaled pixels above 1x resolution scale. */
void f_7100442a40(Ctx *c);
void h_taa_jitter(Ctx *c) {
    f_7100442a40(c);
    int fw = game_fsr_w, fh = game_fsr_h;
    if (fw > 0 && fh > 0) {
        int ph = game_fsr_phases;
        if (ph < 8) ph = 8;
        uint32_t idx = (g_taa_phase % (uint32_t)ph) + 1u;
        float hx = lm3_halton(idx, 2u) - 0.5f;
        float hy = lm3_halton(idx, 3u) - 0.5f;
        c->v[0].d[0] = c->v[0].d[1] = 0; c->v[0].f[0] = (2.0f / (float)fw) * hx;
        c->v[1].d[0] = c->v[1].d[1] = 0; c->v[1].f[0] = (2.0f / (float)fh) * hy;
        return;
    }
    float sx = game_rs_sx, sy = game_rs_sy;
    if (sx > 0.0f && sx != 1.0f) c->v[0].f[0] /= sx;
    if (sy > 0.0f && sy != 1.0f) c->v[1].f[0] /= sy;
}

/* RenderCamera::Update (f_710067b130): advances the TAA jitter phase once per main-scene update (byte at +648 != 0)
 * and snapshots the updated View (+8), JitteredProj (+72), JitteredVP (+136) and InvView (+200) matrices into
 * game_cam_ring in column-vector row-major order for FSR / DLSS / FSR 4 / Frame Generation. */
void f_710067b130(Ctx *c);
void h_cam_update(Ctx *c) {
    uint64_t cam = c->x[0];
    int main_cam = cam && *(const uint8_t *)(uintptr_t)(cam + 648ULL) != 0;
    if (main_cam) g_taa_phase++;
    f_710067b130(c);
    if (!main_cam) return;
    const float *view = (const float *)(uintptr_t)(cam + 8ULL);
    const float *proj = (const float *)(uintptr_t)(cam + 72ULL);
    const float *jvp  = (const float *)(uintptr_t)(cam + 136ULL);
    const float *invv = (const float *)(uintptr_t)(cam + 200ULL);
    if (proj[11] < -0.5f && proj[3] == 0.0f && proj[7] == 0.0f && proj[15] == 0.0f) {
        uint64_t seq = game_cam_seq + 1u;
        float *dst = game_cam_ring[seq & 15u].m;
        for (int r = 0; r < 4; r++) {
            for (int col = 0; col < 4; col++) {
                dst[0  + r * 4 + col] = view[col * 4 + r];
                dst[16 + r * 4 + col] = proj[col * 4 + r];
                dst[32 + r * 4 + col] = jvp[col * 4 + r];
                dst[48 + r * 4 + col] = invv[col * 4 + r];
            }
        }
        __sync_synchronize();
        game_cam_seq = seq;
    }
}

/* Motion vectors for moving objects (runtime/nvn_vk_fsr.c fsr_mv_last): by the address of an object's constant-buffer
 * slot this frame, the slot it used last frame. A game fills it from a host override of its upload; empty (as here),
 * objects keep the camera's vector. */
typedef struct { volatile uint64_t dst, prev; } GameMvPair;
__declspec(dllexport) GameMvPair game_mv_pairs[1 << 16];

/* graphics.ini frame_rate = 60 .. 120: the game's step keeps the time a hitch takes (cutscene sound ahead of the picture).
 * FrameTimer::Update (0x79f320) steps by 0.8 x the last step + 0.2 x the mean of the middle 7 of the last 11 frame times
 * (main+0x13c91ec, +0x13c90a8), so a long frame is left out of the mean and its time is never stepped, while Wwise plays
 * the cutscene's sound on in real time. A console at 30 fps does not hitch; a PC at 60 and above does, and every hitch put the
 * picture further behind (measured, 100 ms hitches: 95 ms each lost at 120 fps). Here the time not stepped is owed: what
 * is over one step is paid at once, in steps of at most 1/30 s (the game's own at 30 fps), so a hitch's time lands within
 * a few frames of it (one just before a cutscene's sound starts must not put the picture ahead); the rest, the jitter of
 * frames, an eighth a frame, so the game's smoothing still smooths. The timer (main+0x1c73e78), as
 * floats: [2] this frame's time in s (the game caps it at 0.35), [3] the time scale, [4] step x scale, [5] step; [5] is
 * also the game's "last step", so its own value goes back before it runs again. 30 fps (the game as made): unchanged. */
void f_710079f320(Ctx *c);
void h_frame_timer(Ctx *c) {
    static float own;
    static double owed;
    float *t = (float *)(uintptr_t)0x7101c73e78ULL;
    if (*(const float *)(uintptr_t)0x71013c94dcULL == 100.0f / 3.0f) { own = 0.0f; owed = 0.0; f_710079f320(c); return; }      /* the frame time lm3_imports.c sets above 30, read each frame: the Settings pages change it */
    if (own > 0.0f) t[5] = own;
    f_710079f320(c);
    own = t[5];
    owed += (double)t[2] - own;
    if (owed > 1.0) owed = 1.0; else if (owed < -1.0) owed = -1.0;      /* a stall longer than a second is not made up */
    double pay = owed > own ? owed - own : owed / 8.0, most = 1.0 / 30.0 - own;
    if (pay > most) pay = most > 0.0 ? most : 0.0; else if (pay < -0.5 * own) pay = -0.5 * own;
    owed -= pay;
    t[5] = own + (float)pay;
    t[4] = t[5] * t[3];
}

/* Gallery / FE synchronous archive unload (Archive::Unload, 0x1e6f0, vtable 0x1692190+0x18): when an entity is marked
 * for deletion (vtable+0x28, 0x9501e0) it is appended to the circular pending-deletion list rooted at EntityManager+0x10
 * (EntityManager = *(main+0x1ca4dc8)), which is only drained inside 30 Hz GameSimulation (0x737780 -> 0x94b600).
 * At frame_rate > 30, FEManager::Update runs every rendered frame while GameSimulation skips 1-3 frames between 30 Hz
 * steps, so Gallery's one-frame-later synchronous bundle unload (0x68dfc0 with async=0 -> 0x1e6f0 with x1=0) frees the
 * bundle's skeleton OBJECTS slots before the pending ghost entity is destroyed and unregistered; Rare Ghosts (Group 3)
 * even unloads on the same frame at 30 fps. RenderManager::RenderFrame (0x464920) then dereferences the freed OBJECTS
 * slot and crashes. Draining the already-queued deletions right before a synchronous archive unload preserves the game's
 * 30 Hz simulation timing while guaranteeing no live entity still references assets the unload is about to free. */
void f_710001e6f0(Ctx *c);
void h_archive_unload(Ctx *c) {
    if ((c->x[1] & 1) == 0) {
        uint64_t mgr = *(const uint64_t *)(uintptr_t)0x7101ca4dc8ULL;
        if (mgr && *(const uint64_t *)(uintptr_t)(mgr + 16)) {
            uint64_t a0 = c->x[0], a1 = c->x[1], a2 = c->x[2], a3 = c->x[3], lr = c->x[30];
            while (*(uint64_t *)(uintptr_t)(mgr + 16)) {
                uint64_t tail = *(uint64_t *)(uintptr_t)(mgr + 16);
                *(uint64_t *)(uintptr_t)(mgr + 16) = 0;
                uint64_t cur = *(uint64_t *)(uintptr_t)(tail + 24);
                for (;;) {
                    uint64_t next = *(uint64_t *)(uintptr_t)(cur + 24);
                    *(uint64_t *)(uintptr_t)(cur + 24) = 0;
                    uint64_t vt = *(uint64_t *)(uintptr_t)cur;
                    c->x[0] = cur;
                    c->x[30] = 0x710094ba64ULL;
                    call_indirect(c, *(const uint64_t *)(uintptr_t)(vt + 128));
                    if (cur == tail) break;
                    cur = next;
                }
            }
            c->x[0] = a0; c->x[1] = a1; c->x[2] = a2; c->x[3] = a3; c->x[30] = lr;
        }
    }
    f_710001e6f0(c);
}

/* The job system's try-to-run-one-job f_71007a91e0 (own queue, global queue). Its results: 1 and 5 after it ran a job,
 * 0 for empty queues, and 2, 4, 6, -6 or (limit << 3) | 4 when it ran nothing because the head entry is a group marker
 * that is not ready yet. Its callers (0x71007a4354, 0x71007a9184, 0x71007a963c, 0x71007a9d0c) try again at once for any
 * non-zero result and wait on their own for 0. So an even, non-zero result is a poll for work another worker is doing,
 * and back-to-back polls back off (os_threads.c os_idle_poll) instead of spinning a whole host core (Linux high CPU temps). */
void f_71007a91e0(Ctx *c);
void os_idle_poll(void);
void h_job_try(Ctx *c) {
    f_71007a91e0(c);
    if (c->x[0] && !(c->x[0] & 1)) os_idle_poll();
}

/* JobGroup wait f_71007a9b90's last spin (patched in at 0x71007a9d4c, games/lm3/hlbuild/mod.rs): every job of the group
 * x19 is taken and the waiter waits for its pending count (+8) to reach 0 while the other workers finish them. The
 * console spins on its own core here; the same wait with the idle backoff. */
void h_group_wait(Ctx *c) {
    const volatile uint32_t *pending = (const volatile uint32_t *)(uintptr_t)(c->x[19] + 8);
    while (__atomic_load_n(pending, __ATOMIC_ACQUIRE)) os_idle_poll();
}
