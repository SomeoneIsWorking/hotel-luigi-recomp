/* Imports of Luigi's Mansion 3's main (nnSdk 7.3.2) that the shared runtime had no handler for, reached at boot.
 * Registered by boot.c after b3_imports.c (later registrations replace earlier ones). Each one says what it models. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "runtime.h"
#include "hostrt.h"
#include "gfx_options.h"
#include "plat.h"
#include "mp_net.h"

#define A0 (c->x[0])
#define A1 (c->x[1])
#define A2 (c->x[2])
#define A3 (c->x[3])
#define RET(v) (c->x[0] = (uint64_t)(v))

static void nothing(Ctx *c) { (void)c; }
static void ret0(Ctx *c) { RET(0); }

/* void sincosf(float x, float *sin, float *cos) */
static void c_sincosf(Ctx *c) { float x = c->v[0].f[0]; *(float *)(uintptr_t)A0 = sinf(x); *(float *)(uintptr_t)A1 = cosf(x); }

/* nn::os::GetHostArgv: no arguments on a retail console; an argv that is only its terminator */
static uint64_t g_argv[1];
static void os_GetHostArgv(Ctx *c) { RET((uint64_t)(uintptr_t)g_argv); }

/* nn::hid::GetTouchScreenState<1>: docked, no touch can arrive: a state with no touches (0x38 bytes) */
static void hid_GetTouchScreenState1(Ctx *c) { memset((void *)(uintptr_t)A0, 0, 0x38); }
/* nn::hid::GetNpadControllerColor: hid 604 (0x4b8ca), "no controller of that kind": the game keeps its default colours */
static void hid_NoControllerColor(Ctx *c) { RET(0x4b8ca); }
/* nn::oe::GetExpectedVolumeBalance(float *main, float *library applet) */
static void oe_GetExpectedVolumeBalance(Ctx *c) { *(float *)(uintptr_t)A0 = 1.0f; *(float *)(uintptr_t)A1 = 1.0f; }
/* nn::web::ShowOfflineHtmlPage(OfflineHtmlPageReturnValue *out, const ShowOfflineHtmlPageArg &arg):
 * the pause-menu / ScareScraper Guide opens Switch's Offline Web library applet. guide.c shows the pages; the applet is then
 * reported as closed, so the game's Launch Offline Web Viewer thread clears its flag and returns to its menu (issue #86). */
void guide_show(const char *page);
static void web_ShowOfflineHtmlPage(Ctx *c) {
    const char *doc = "?";
    char docbuf[256];
    if (A1) {
        const uint8_t *arg = (const uint8_t *)(uintptr_t)A1;
        uint16_t count = rd16(A1);
        size_t off = 8;
        for (uint16_t i = 0; i < count && off + 8 <= 0x2000; i++) {
            uint16_t kind = rd16(A1 + off);
            uint16_t sz = rd16(A1 + off + 2);
            if (off + 8 + sz > 0x2000) break;
            if (kind == 6 && sz > 0) {
                size_t n = sz < sizeof docbuf - 1 ? sz : sizeof docbuf - 1;
                memcpy(docbuf, arg + off + 8, n);
                docbuf[n] = '\0';
                doc = docbuf;
                break;
            }
            off += 8 + sz;
        }
    }
    guide_show(doc);
    if (A0) {
        memset((void *)(uintptr_t)A0, 0, 0x1010);
        wr32(A0, 2); /* OfflineExitReason_WindowClosed */
    }
    trace_printf("     nn::web::ShowOfflineHtmlPage (%s) -> WindowClosed\n", doc);
    RET(0);
}
static void c_isalnum(Ctx *c) { RET(isalnum((int)A0) != 0); }
static void c_isxdigit(Ctx *c) { RET(isxdigit((int)A0) != 0); }
static void c_strpbrk(Ctx *c) { RET((uint64_t)(uintptr_t)strpbrk((const char *)(uintptr_t)A0, (const char *)(uintptr_t)A1)); }
static void c_puts(Ctx *c) { RET(puts((const char *)(uintptr_t)A0)); }
static void c_strtod(Ctx *c) { c->v[0].df[0] = strtod((const char *)(uintptr_t)A0, (char **)(uintptr_t)A1); }
static void c_memset_s(Ctx *c) { memset((void *)(uintptr_t)A0, (int)A2, A3 < A1 ? A3 : A1); RET(0); }   /* (dest, destsz, ch, count) */

/* nn::hid::detail::EnqueueVibrationValue(handle, value): sent at once by the runtime's SendVibrationValue (nnhid.c) */
static void hid_EnqueueVibrationValue(Ctx *c) {
    ImportFn send = import_lookup_any("_ZN2nn3hid18SendVibrationValueERKNS0_21VibrationDeviceHandleERKNS0_14VibrationValueE");
    if (send) send(c);
    RET(0);                                                     /* Result: success (the SDK aborts on anything else) */
}

/* nn::hid::GetNpadState(NpadFullKeyState *, id): the runtime's own, then at player 1's Discord's turn (presence.c) and,
 * with LM3_DEBUG, the debug menu's (debug_menu.c) */
int lm3_debug_tick(Ctx *c, uint64_t pad); void lm3_debug_boot(void); int lm3_debug_on(void); void lm3_presence_tick(Ctx *c);
/* graphics.ini hud = off (#118; game_shim_eh.c hud_hidden). The game picks the HUD's state only when a level starts or
 * the pause menu closes, so a change made in a level (PC Settings) asks it again here, on the game's own thread: its
 * "show the HUD" function (main+0xcf8f0) for the HUD last shown, only while GameplayState (main+0x1c69230) is the top
 * state of the GameStateManager (*(main+0x1cea920): count, +8 the stack). Paused: closing the menu asks anyway. */
__declspec(dllimport) extern volatile int game_hide_hud;
__declspec(dllimport) extern volatile uint64_t game_hud_obj;
void port_online_tick(void);      /* port_pages.c */
__declspec(dllimport) extern volatile int game_ss_timer_off;      /* graphics.ini scarescraper_timer = off (#188; game_shim_eh.c h_tt_update) */
__declspec(dllimport) extern volatile int game_ss_traps_off;      /* graphics.ini scarescraper_traps = off (#188; game_shim_eh.c h_trap_release_secs) */
static void hud_option_tick(Ctx *c) {
    static int was = -1;
    int now = gfx_options()->hide_hud;
    game_hide_hud = now;
    if (was >= 0 && now != was && game_hud_obj) {
        uint64_t m = *(uint64_t *)(uintptr_t)(GUEST_BASE + 0x1cea920);
        uint32_t n = m ? *(uint32_t *)(uintptr_t)m : 0;
        uint64_t top = n ? *(uint64_t *)(uintptr_t)(*(uint64_t *)(uintptr_t)(m + 8) + (n - 1) * 8ull) : 0;
        if (top == GUEST_BASE + 0x1c69230) { Ctx keep = *c; c->x[0] = game_hud_obj; call_guest(c, GUEST_BASE + 0xcf8f0); *c = keep; }
    }
    was = now;
}
static ImportFn g_pad_state;
static void hid_GetNpadState_tick(Ctx *c) {
    uint64_t out = A0;
    uint32_t id = *(uint32_t *)(uintptr_t)A1;
    g_pad_state(c);
    if (id) return;
    hud_option_tick(c);
    int alone = mp_node_count() < 2;      /* traps: only for a room of this PC alone, they'd change the run for others */
    game_ss_timer_off = gfx_options()->ss_timer_off && (alone || mp_is_host());      /* the host's clock is the room's */
    game_ss_traps_off = gfx_options()->ss_traps_off && alone;
    port_online_tick();
    lm3_presence_tick(c);
    if (lm3_debug_on() && lm3_debug_tick(c, *(uint64_t *)(uintptr_t)(out + 8))) memset((void *)(uintptr_t)(out + 8), 0, 0x18);      /* buttons and sticks, as nnhid.c pad_gate */
}

static const ImportDef lm3_imports[] = {
    {"_ZN2nn3hid6detail21EnqueueVibrationValueERKNS0_21VibrationDeviceHandleERKNS0_14VibrationValueE", hid_EnqueueVibrationValue},
    {"_ZN2nn3hid6detail28FlushEnqueuedVibrationValuesEv", ret0},      /* Result: success */
    {"_ZN2nn3hid19GetTouchScreenStateILm1EEEvPNS0_16TouchScreenStateIXT_EEE", hid_GetTouchScreenState1},
    {"_ZN2nn3hid21InitializeTouchScreenEv", nothing},
    {"_ZN2nn3hid22GetNpadControllerColorEPNS0_19NpadControllerColorERKj", hid_NoControllerColor},
    {"_ZN2nn3hid22GetNpadControllerColorEPNS0_19NpadControllerColorES2_RKj", hid_NoControllerColor},
    {"_ZN2nn3hid17StopSixAxisSensorERKNS0_19SixAxisSensorHandleE", nothing},
    {"_ZN2nn3hid30SetNpadJoyAssignmentModeSingleERKj", nothing},
    {"_ZN2nn3hid14DisconnectNpadERKj", nothing},
    /* notifications and performance settings change nothing on a PC */
    {"_ZN2nn2oe42SetOperationModeChangedNotificationEnabledEb", nothing},
    {"_ZN2nn2oe44SetPerformanceModeChangedNotificationEnabledEb", nothing},
    {"_ZN2nn2oe28SetResumeNotificationEnabledEb", nothing},
    {"_ZN2nn2oe31EnterExitRequestHandlingSectionEv", nothing},
    {"_ZN2nn2oe31LeaveExitRequestHandlingSectionEv", nothing},
    {"_ZN2nn2oe27SetPerformanceConfigurationENS0_15PerformanceModeEi", nothing},
    {"_ZN2nn2oe24GetExpectedVolumeBalanceEPfS1_", oe_GetExpectedVolumeBalance},
    {"_ZN2nn2oe24SetExpectedVolumeBalanceEff", nothing},
    /* offline web applet: the Guide of the pause menu and of the ScareScraper */
    {"_ZN2nn3web19ShowOfflineHtmlPageEPNS0_26OfflineHtmlPageReturnValueERKNS0_22ShowOfflineHtmlPageArgE", web_ShowOfflineHtmlPage},
    {"_ZN2nn3web26RequestExitOfflineHtmlPageEv", nothing},
    /* the GPU driver's own memory: the runtime is the driver here */
    {"_ZN2nn2vi16ListFrameHistoryEPNS0_9FrameInfoEiPKNS0_5LayerE", ret0},     /* no frame records kept: 0 entries (the game's frame-time statistics) */
    {"_ZN2nv18InitializeGraphicsEPvm", nothing},
    {"_ZN2nv20SetGraphicsAllocatorEPFPvmmS0_EPFvS0_S0_EPFS0_S0_mS0_ES0_", nothing},
    {"isalnum", c_isalnum}, {"isxdigit", c_isxdigit}, {"strpbrk", c_strpbrk}, {"puts", c_puts}, {"strtod", c_strtod}, {"memset_s", c_memset_s},
    {"sincosf", c_sincosf},
    {"_ZN2nn2os11GetHostArgcEv", ret0},
    {"_ZN2nn2os11GetHostArgvEv", os_GetHostArgv},
    /* the module list is for the game's crash reports: none */
    {"_ZN2nn4diag40GetRequiredBufferSizeForGetAllModuleInfoEv", ret0},
    {"_ZN2nn4diag16GetAllModuleInfoEPPNS0_10ModuleInfoEPvm", ret0},
    {"_ZN2nn4diag26SetAssertionFailureHandlerEPFNS0_25AssertionFailureOperationERKNS0_13AssertionInfoEE", nothing},
    {"_ZN2nn2os21SetDyingMessageRegionEmm", nothing},
    {"_ZN2nn2oe10InitializeEv", nothing},
    {"_ZN2nn2fs12SetAllocatorEPFPvmEPFvS1_mE", nothing},      /* the runtime's nn::fs allocates on the host */
    {"_ZN2nn3aoc16ListAddOnContentEPiii", ret0},              /* no add-on content installed */
};

/* graphics.ini frame_rate = 60 .. 120 and aspect_ratio: the two constants of main's read-only data that the 60 FPS and 21:9
 * mods patch, set from the options instead (boot.c, once the window is made (aspect_ratio = auto) and before the game starts;
 * frame_rate again whenever the Settings pages change it, lm3_frame_rate_apply).
 * At 60 and above the game's own frame limiter is also switched off (the longest it may wait, 350 ms, becomes 0): the
 * runtime's clock releases the game every frame (display.c), and with both waiting they took turns (53 fps in the lobby
 * at 60). The frame time itself stays the mod's value: other code reads it (halved, it made the save thumbnail four
 * times darker, 2026-11-12), so it is not the place to switch the limiter off.
 * The rest of each mod: the present interval (display.c display_set_interval) and the game's screen-shape function
 * (game_shim_eh.c h_aspect). A constant that is not the expected one (another build of main) is left alone. */
static void put_const(uint64_t off, float now, const char *what) {
    float *p = (float *)(uintptr_t)(GUEST_BASE + off);
    if (*p == now) return;
    float was = *p;
    void *page = (void *)((uintptr_t)p & ~(uintptr_t)0xfff);      /* read-only by now (hostrt.c), unless HL_NO_PROTECT */
    plat_protect(page, 0x1000, PLAT_RW);
    *p = now;
    if (!getenv("HL_NO_PROTECT")) plat_protect(page, 0x1000, PLAT_RO);
    printf("lm3: %s: main+0x%llx %g -> %g\n", what, (unsigned long long)off, was, now);
}
static int const_is(uint64_t off, float was, const char *what) {
    float v = *(const float *)(uintptr_t)(GUEST_BASE + off);
    if (v != was) printf("lm3: %s: main+0x%llx is %g, not %g: left alone\n", what, (unsigned long long)off, v, was);
    return v == was;
}
static void set_const(uint64_t off, float was, float now, const char *what) { if (const_is(off, was, what)) put_const(off, now, what); }
/* frame_rate's two constants, at the start and whenever the Settings pages change it (the game reads both every frame,
 * f_71007a3e70); 30 puts the game's own values back */
static int g_rate_consts = -1;                     /* main's constants are the ones expected (checked once, at the start) */
void lm3_frame_rate_apply(void) {
    int rate = gfx_options()->frame_rate;
    const char *ft = getenv("LM3_FRAME_MS");        /* test: the game's own frame time target, whatever frame_rate says */
    if (g_rate_consts < 0) g_rate_consts = const_is(0x13c94dc, 100.0f / 3.0f, "frame_rate, the frame time in ms") && const_is(0x13c8e64, 350.0f, "frame_rate, the longest wait of the game's own limiter in ms");
    if (!g_rate_consts) return;
    put_const(0x13c94dc, ft ? (float)atof(ft) : rate > 30 ? 1000.0f / (float)rate : 100.0f / 3.0f, "frame_rate, the frame time in ms");
    put_const(0x13c8e64, rate > 30 && !getenv("LM3_KEEP_LIMITER") ? 0.0f : 350.0f, "frame_rate, the longest wait of the game's own limiter in ms");
}
/* Retail Luigi's Mansion 3 (v1.4.0) asset bug workaround (GitHub issue #67):
 * Luigi's Prologue handheld flashlight submesh (1091 verts, 1548 tris, all bound 100% to bone 25) is stored in
 * global.data (block #54, uncompressed 0x399a7a0..0x39b9630) with all 1091 base vertices collapsed to a ~0.1 mm point
 * at (-2.137, 0.179, 0.699) so the flashlight hides when Luigi equips the Poltergust (morph weight = 0). When Luigi
 * holds the flashlight in the Prologue (morph weight -> 1), 23 of its 24 connected components (1065 verts) expand to
 * the flashlight body in his hand (bind-space x in [-2.506, -2.122]), but one stray 26-vertex, 32-triangle component
 * (vertices 879..904, morph indices 880..905) has retail morph deltas around (+1.87, -0.18, -0.30), placing it 2.24 m
 * away at (-0.259, 0.030, 0.431), roughly 2.1 m below the floor and 0.75 m behind Luigi. Because it sits under the floor,
 * its back faces fail depth in the character pass, stamp the occluded-character stencil bit (0x04), expand Luigi's
 * skinned AABB downward, and cause SilhouettePost to draw a dark speck near the bottom of the screen whenever Luigi
 * moves near the top of a room before obtaining the Poltergust.
 *
 * The 1-morph-target CPU skinning job (main+0x4dffd0) is only invoked indirectly via its vtable slot (main+0x16be958).
 * Wrapping that slot lets us recognize the exact retail global.data morph delta buffer on its first skinning pass and
 * zero the position deltas of entries 880..905 in place so those 26 stray vertices remain collapsed at their 0.1 mm
 * base-mesh point inside the flashlight tail cap (matching the unequipped state). Set LM3_KEEP_FLASHLIGHT_SPECK=1 to
 * keep retail behavior. */
#define LM3_SKIN_MORPH_VTABLE_OFF 0x16be958ULL
#define LM3_SKIN_MORPH_FN_OFF     0x4dffd0ULL

static SRWLOCK g_fl_morph_lock = SRWLOCK_INIT;

static int lm3_fix_flashlight_morph_deltas(uint32_t *del) {
    /* Fast lock-free check on entry 880's X delta (+1.869874f = 0x3fef5809) before taking the lock. */
    if (*(const volatile uint32_t *)(del + 880 * 12) != 0x3fef5809u) return 0;
    int patched = 0;
    AcquireSRWLockExclusive(&g_fl_morph_lock);
    /* Verify the exact retail global.data fingerprint: zero sentinel del[0], body vert del[1], and stray endpoints del[880] & del[905]. */
    if (del[0] == 0u && del[1] == 0u && del[2] == 0u &&
        del[1 * 12 + 0] == 0xbeb9f278u && del[1 * 12 + 1] == 0xbd043e88u && del[1 * 12 + 2] == 0xbec0a425u &&
        del[880 * 12 + 0] == 0x3fef5809u && del[880 * 12 + 1] == 0xbe368f8fu && del[880 * 12 + 2] == 0xbe9a5ee7u &&
        del[905 * 12 + 0] == 0x3ff34580u && del[905 * 12 + 1] == 0xbe111441u && del[905 * 12 + 2] == 0xbe8c614eu) {
        /* Clear 881..905 first and 880 last so a concurrent lock-free reader never skips a partially patched buffer. */
        for (int i = 881; i <= 905; i++) {
            del[i * 12 + 0] = 0u;
            del[i * 12 + 1] = 0u;
            del[i * 12 + 2] = 0u;
        }
        del[880 * 12 + 1] = 0u;
        del[880 * 12 + 2] = 0u;
        *(volatile uint32_t *)(del + 880 * 12 + 0) = 0u;
        patched = 1;
    }
    ReleaseSRWLockExclusive(&g_fl_morph_lock);
    if (patched)
        printf("lm3: issue #67 workaround (retail global.data asset bug): collapsed 26 stray Prologue flashlight morph vertices (879..904)\n");
    return patched;
}

static void lm3_skin_morph_job(Ctx *c) {
    uint64_t arg = c->x[0];
    if (arg) {
        uint64_t job = *(const uint64_t *)(uintptr_t)(arg + 16);
        if (job) {
            const uint16_t *cnt = *(const uint16_t *const *)(uintptr_t)(job + 160);
            if (cnt && cnt[0] == 1091u && cnt[1] == 0u && cnt[2] == 0u && cnt[3] == 0u) {
                uint64_t morph = *(const uint64_t *)(uintptr_t)(job + 80);
                if (morph) {
                    const uint16_t *midx = *(const uint16_t *const *)(uintptr_t)(morph + 0);
                    uint32_t *del = *(uint32_t *const *)(uintptr_t)(morph + 8);
                    /* Verify midx[0..1090] maps through 1..1091 before indexing del[880..905], so any
                     * other 1091-vertex mesh with a smaller morph delta table is never read out of bounds. */
                    if (midx && del &&
                        midx[0] == 1u && midx[879] == 880u && midx[904] == 905u && midx[1090] == 1091u)
                        lm3_fix_flashlight_morph_deltas(del);
                }
            }
        }
    }
    call_guest(c, GUEST_BASE + LM3_SKIN_MORPH_FN_OFF);
}

static void lm3_hook_flashlight_morph_job(void) {
    if (getenv("LM3_KEEP_FLASHLIGHT_SPECK")) return;
    uint64_t *slot = (uint64_t *)(uintptr_t)(GUEST_BASE + LM3_SKIN_MORPH_VTABLE_OFF);
    uint64_t want = GUEST_BASE + LM3_SKIN_MORPH_FN_OFF;
    if (*slot != want) {
        printf("lm3: flashlight morph workaround: main+0x%llx is 0x%llx, not 0x%llx: left alone\n",
               (unsigned long long)LM3_SKIN_MORPH_VTABLE_OFF, (unsigned long long)*slot, (unsigned long long)want);
        return;
    }
    *slot = hostfn_address("lm3_skin_morph_job", lm3_skin_morph_job);
}

/* CPU skinning jobs (reached only through their vtable slots):
 *   - main+0x5ae930 (slot +0x16c0ba8): plain 1..4-bone skinning (counts at *(job+80))
 *   - main+0x4dae80 (slot +0x16be7a8): plain 1..4-bone skinning + AABB (min/max at job+112/+128, counts at *(job+144))
 *   - main+0x520aa0 (slot +0x16bf9a8): 1..4-bone skinning + 4x4x4 cubic Bezier FFD lattice + AABB (lattice at *(job+80),
 *     min/max at job+128/+144, counts at *(job+160)) — Gooigi's squishy body deformation (issue #208)
 *   - main+0x5f24f0 (slot +0x16c1d78): 1..4-bone skinning + 4x4x4 cubic Bezier FFD lattice, no AABB (lattice at *(job+72),
 *     counts at *(job+80))
 * Every frame, for each skinned mesh, the vertices of 1, 2, 3 and 4 bones get position, normal and tangent from the bone
 * matrices blended by weight (and, for Gooigi's FFD meshes, evaluated through a 4x4x4 cubic Bezier lattice at both p and
 * p + 0.01*n). The lifted NEON keeps the vector registers in Ctx and invokes scalar fmaf() four times per FMLA — over 400
 * scalar calls per vertex in the FFD jobs, which stalls one worker core for 30+ ms on pre-FMA3 CPUs (and ~1.4 ms even on a
 * 7800X3D) while the other threads spin on the job group. These native jobs run the same operations in the same order in
 * SSE + FMA (or SSE2 with hl_fmadd_ps_soft through doubles on CPUs without FMA3, soft_fmaf.h), so every output word and
 * AABB float matches bit for bit (HL_SKIN_CHECK=1 compares against the lifted functions on every job; HL_SKIN_NATIVE=0
 * keeps the lifted ones). */
#define LM3_SKIN_VTABLE_OFF          0x16c0ba8ULL
#define LM3_SKIN_FN_OFF              0x5ae930ULL
#define LM3_SKIN_AABB_VTABLE_OFF     0x16be7a8ULL
#define LM3_SKIN_AABB_FN_OFF         0x4dae80ULL
#define LM3_SKIN_FFD_AABB_VTABLE_OFF 0x16bf9a8ULL
#define LM3_SKIN_FFD_AABB_FN_OFF     0x520aa0ULL
#define LM3_SKIN_FFD_VTABLE_OFF      0x16c1d78ULL
#define LM3_SKIN_FFD_FN_OFF          0x5f24f0ULL
#if defined(__x86_64__) || defined(_M_X64)      /* the native jobs are SSE + FMA / SSE2: Linux AArch64 and macOS keep the lifted ones */
#include <immintrin.h>
#include "soft_fmaf.h"
static int g_skin_check;
static inline void skin_store(float *o, __m128 p, __m128 n, __m128 t, const uint32_t *in) {
    uint32_t *u = (uint32_t *)o;
    float f[4];
    _mm_storeu_ps(f, p); o[0] = f[0]; o[1] = f[1]; o[2] = f[2]; u[3] = in[3];
    _mm_storeu_ps(f, n); o[4] = f[0]; o[5] = f[1]; o[6] = f[2]; u[7] = in[7];
    _mm_storeu_ps(f, t); o[8] = f[0]; o[9] = f[1]; o[10] = f[2]; u[11] = in[11];
}
static inline __m128 skin_with_w(__m128 p, const float *wptr) {
    __m128 zw = _mm_unpacklo_ps(_mm_movehl_ps(p, p), _mm_load_ss(wptr));
    return _mm_movelh_ps(p, zw);
}
static inline float ffd_hsum_add(__m128 v) {               /* (v0 + v2) + (v1 + v3): matches v_ext(..., 8) + F_ADD(2) + faddp */
    __m128 s = _mm_add_ps(v, _mm_movehl_ps(v, v));
    return _mm_cvtss_f32(_mm_add_ss(s, _mm_shuffle_ps(s, s, 1)));
}
static inline float ffd_hsum_addp(__m128 d) {              /* (d2 + d3) + (d0 + d1): matches v_ext(..., 8) + F_ADDP(2) + faddp */
    __m128 p01 = _mm_add_ss(d, _mm_shuffle_ps(d, d, 1));
    __m128 p23 = _mm_add_ss(_mm_movehl_ps(d, d), _mm_shuffle_ps(d, d, 3));
    return _mm_cvtss_f32(_mm_add_ss(p23, p01));
}
#define SK_S(i) _mm_set1_ps(fin[i])
#define SK_COL(m, k) _mm_loadu_ps((m) + 4 * (k))
#define SKIN_RUN_IMPL    skin_run_impl
#define SKIN_RUN         skin_run
#define SKIN_AABB_RUN    skin_aabb_run
#define SKIN_FFD_EVAL    skin_ffd_eval
#define SKIN_FFD_IMPL    skin_ffd_impl
#define SKIN_FFD_RUN     skin_ffd_run
#define SKIN_FFD_AABB_RUN skin_ffd_aabb_run
#define SKIN_ATTR        __attribute__((target("fma")))
#define SK_FMA(a, s, acc) _mm_fmadd_ps((a), (s), (acc))
#include "lm3_skin_run.h"
#include "lm3_skin_ffd_run.h"
#undef SKIN_RUN_IMPL
#undef SKIN_RUN
#undef SKIN_AABB_RUN
#undef SKIN_FFD_EVAL
#undef SKIN_FFD_IMPL
#undef SKIN_FFD_RUN
#undef SKIN_FFD_AABB_RUN
#undef SKIN_ATTR
#undef SK_FMA
/* the same for a CPU without FMA3 (before Intel Haswell and AMD Piledriver; issues #191, #208): fused products through doubles */
#define SKIN_RUN_IMPL    skin_run_impl_sse2
#define SKIN_RUN         skin_run_sse2
#define SKIN_AABB_RUN    skin_aabb_run_sse2
#define SKIN_FFD_EVAL    skin_ffd_eval_sse2
#define SKIN_FFD_IMPL    skin_ffd_impl_sse2
#define SKIN_FFD_RUN     skin_ffd_run_sse2
#define SKIN_FFD_AABB_RUN skin_ffd_aabb_run_sse2
#define SKIN_ATTR
#define SK_FMA(a, s, acc) hl_fmadd_ps_soft((a), (s), (acc))
#include "lm3_skin_run.h"
#include "lm3_skin_ffd_run.h"
typedef void (*SkinRunFn)(uint64_t job, float *out_base, float *aabb_out);
static SkinRunFn g_skin_run          = skin_run_sse2;
static SkinRunFn g_skin_aabb_run     = skin_aabb_run_sse2;
static SkinRunFn g_skin_ffd_run      = skin_ffd_run_sse2;
static SkinRunFn g_skin_ffd_aabb_run = skin_ffd_aabb_run_sse2;
static void lm3_skin_exec(Ctx *c, const char *kind, SkinRunFn fn, uint64_t lifted_off, uint32_t cnt_off, uint32_t aabb_off, uint64_t done_ret, uint64_t flush_ret) {
    uint64_t arg = c->x[0], grp = *(const uint64_t *)(uintptr_t)(arg + 8), job = *(const uint64_t *)(uintptr_t)(arg + 16);
    const uint16_t *cnt = (const uint16_t *)(uintptr_t)*(const uint64_t *)(uintptr_t)(job + cnt_off);
    float *out = (float *)(uintptr_t)*(const uint64_t *)(uintptr_t)(job + 64);
    float *aabb = aabb_off ? (float *)(uintptr_t)(job + aabb_off) : NULL;
    uint32_t nv = (uint32_t)cnt[0] + cnt[1] + cnt[2] + cnt[3];
    if (g_skin_check) {                                    /* TEST ONLY: ours into a copy, then the lifted function in full */
        static volatile LONG64 jobs, verts, bad;
        float *mine = (float *)malloc((size_t)nv * 48 + 16);
        float my_aabb[8];
        if (mine) fn(job, mine, aabb ? my_aabb : NULL);
        call_guest(c, GUEST_BASE + lifted_off);
        if (mine) {
            LONG64 b = 0, ab = 0;
            for (uint32_t i = 0; i < nv * 12; i++) if (memcmp(&mine[i], &out[i], 4)) b++;
            if (aabb) for (int i = 0; i < 8; i++) if (memcmp(&my_aabb[i], &aabb[i], 4)) ab++;
            if ((b || ab) && InterlockedIncrement64(&bad) <= 10)
                printf("lm3: skinning check (%s): job %llx, %u vertices: %lld vert words, %lld aabb words differ from lifted\n",
                       kind, (unsigned long long)job, nv, (long long)b, (long long)ab);
            LONG64 n = InterlockedIncrement64(&jobs); InterlockedAdd64(&verts, nv);
            if (n % 20000 == 0) printf("lm3: skinning check: %lld jobs, %lld vertices compared, %lld jobs with a difference\n", (long long)n, (long long)verts, (long long)bad);
            free(mine);
        }
        return;
    }
    fn(job, out, aabb);
    {   /* the done callback: a member function pointer {fn, adj} at job+32 on job+16 (virtual when adj is odd) */
        uint64_t cb = *(const uint64_t *)(uintptr_t)(job + 32), adj = *(const uint64_t *)(uintptr_t)(job + 40);
        uint64_t self = job + 16 + (uint64_t)((int64_t)adj >> 1);
        c->x[8] = job + 16; c->x[10] = adj;
        if (adj & 1) { c->x[8] = *(const uint64_t *)(uintptr_t)self; cb = *(const uint64_t *)(uintptr_t)(c->x[8] + cb); }
        c->x[9] = cb; c->x[0] = self; c->x[30] = GUEST_BASE + done_ret;
        call_indirect(c, cb);
    }
    if (*(const uint8_t *)(uintptr_t)(job + 60)) {        /* the written range to the GPU's view */
        uint64_t g = *(const uint64_t *)(uintptr_t)(GUEST_BASE + 0x1c68000ULL + 2936), o = *(const uint64_t *)(uintptr_t)(job + 64);
        uint32_t first = *(const uint32_t *)(uintptr_t)(job + 24);
        uint64_t start = o + (uint64_t)first * 48;
        g = *(const uint64_t *)(uintptr_t)(g + 56);
        if (*(const uint64_t *)(uintptr_t)(g + 24) <= start && *(const uint64_t *)(uintptr_t)(g + 32) > start) {
            uint32_t n = *(const uint32_t *)(uintptr_t)(job + 28) - first + *(const uint32_t *)(uintptr_t)(job + 56);
            uint64_t h = *(const uint64_t *)(uintptr_t)(*(const uint64_t *)(uintptr_t)(GUEST_BASE + 0x1ce2000ULL + 664) + 8);
            c->x[0] = h; c->x[1] = start - *(const uint64_t *)(uintptr_t)(h + 256); c->x[2] = (uint64_t)n * 48;
            uint64_t f = *(const uint64_t *)(uintptr_t)(GUEST_BASE + 0x1cd4000ULL + 1896);
            c->x[30] = GUEST_BASE + flush_ret;
            call_indirect(c, f);
        }
    }
    InterlockedDecrement((volatile LONG *)(uintptr_t)(grp + 8));      /* the group's jobs left */
}
static void lm3_skin_job(Ctx *c)          { lm3_skin_exec(c, "plain",    g_skin_run,          LM3_SKIN_FN_OFF,          80,  0,   0x5aede0ULL, 0x5aee50ULL); }
static void lm3_skin_aabb_job(Ctx *c)     { lm3_skin_exec(c, "aabb",     g_skin_aabb_run,     LM3_SKIN_AABB_FN_OFF,     144, 112, 0x4db384ULL, 0x4db3f4ULL); }
static void lm3_skin_ffd_aabb_job(Ctx *c) { lm3_skin_exec(c, "ffd+aabb", g_skin_ffd_aabb_run, LM3_SKIN_FFD_AABB_FN_OFF, 160, 128, 0x521e24ULL, 0x521e94ULL); }
static void lm3_skin_ffd_job(Ctx *c)      { lm3_skin_exec(c, "ffd",      g_skin_ffd_run,      LM3_SKIN_FFD_FN_OFF,      80,  0,   0x5f37d8ULL, 0x5f3848ULL); }
static int lm3_patch_skin_slot(uint64_t vt_off, uint64_t fn_off, const char *name, ImportFn handler) {
    uint64_t *slot = (uint64_t *)(uintptr_t)(GUEST_BASE + vt_off);
    if (*slot != GUEST_BASE + fn_off) {
        printf("lm3: CPU skinning (%s): main+0x%llx is 0x%llx, not main+0x%llx: left lifted\n",
               name, (unsigned long long)vt_off, (unsigned long long)*slot, (unsigned long long)fn_off);
        return 0;
    }
    *slot = hostfn_address(name, handler);
    return 1;
}
static void lm3_hook_skin_job(void) {
    const char *e = getenv("HL_SKIN_NATIVE"), *k = getenv("HL_SKIN_CHECK");
    if (e && !atoi(e)) { printf("lm3: CPU skinning: the lifted function (HL_SKIN_NATIVE=0)\n"); return; }
    int fma = hl_has_fma3() && !getenv("HL_NO_FMA3") && !(e && atoi(e) == 2);     /* HL_SKIN_NATIVE=2 (test): the SSE2 job on a CPU with FMA3 */
    g_skin_check = k && atoi(k);
    if (fma) {
        g_skin_run          = skin_run;
        g_skin_aabb_run     = skin_aabb_run;
        g_skin_ffd_run      = skin_ffd_run;
        g_skin_ffd_aabb_run = skin_ffd_aabb_run;
    }
    int n = 0;
    n += lm3_patch_skin_slot(LM3_SKIN_VTABLE_OFF,          LM3_SKIN_FN_OFF,          "lm3_skin_job",          lm3_skin_job);
    n += lm3_patch_skin_slot(LM3_SKIN_AABB_VTABLE_OFF,     LM3_SKIN_AABB_FN_OFF,     "lm3_skin_aabb_job",     lm3_skin_aabb_job);
    n += lm3_patch_skin_slot(LM3_SKIN_FFD_AABB_VTABLE_OFF, LM3_SKIN_FFD_AABB_FN_OFF, "lm3_skin_ffd_aabb_job", lm3_skin_ffd_aabb_job);
    n += lm3_patch_skin_slot(LM3_SKIN_FFD_VTABLE_OFF,      LM3_SKIN_FFD_FN_OFF,      "lm3_skin_ffd_job",      lm3_skin_ffd_job);
    if (n) printf("lm3: CPU skinning: %d native jobs (%s)%s\n", n, fma ? "SSE + FMA" : "SSE2, this CPU has no FMA3",
                  g_skin_check ? "; TEST: every job checked against the lifted function (HL_SKIN_CHECK)" : "");
}
#else
static void lm3_hook_skin_job(void) { printf("lm3: CPU skinning: the lifted function (the native one is SSE + FMA, x86-64 only)\n"); }
#endif

void port_pages_ready(void);                     /* port_pages.c */
/* Ultrawide NIS cutscene camera Hor+ fix (issue #212):
 * Animated NIS cutscene camera evaluator (main+0x7a5f30, only called via vtable slot main+0x16cf270):
 * when [provider + 0xb4] != 1 (0 in cutscenes, from bit 7 of the NIS camera asset flags at main+0x82e8bc),
 * main+0x7a6908..0x7a694c converts the authored vertical FOV via
 *   fov_y' = 2 * atan(authored_aspect * tan(fov_y / 2) / screen_aspect),
 * locking horizontal FOV to 16:9 and zooming/cropping vertically (Vert-) on ultrawide displays (1.33x at 21:9,
 * 2x at 32:9). When screen_aspect > authored_aspect, forcing mode 1 (Hor+) preserves the authored vertical FOV
 * and expands horizontally like gameplay, then restores the saved mode. Narrower displays (e.g. 16:10) keep
 * mode 0 so they expand vertically (Vert+) instead of cropping the sides. */
#define LM3_NIS_CAM_EVAL_VTABLE_OFF  0x16cf270ULL
#define LM3_NIS_CAM_EVAL_FN_OFF      0x7a5f30ULL

static void lm3_nis_cam_eval(Ctx *c) {
    uint64_t prov = c->x[0], params = c->x[2];
    uint32_t saved_mode = 0;
    int forced = 0;
    if (prov && params) {
        float screen_aspect = *(const float *)(uintptr_t)(params + 4);
        uint32_t handle = *(const uint32_t *)(uintptr_t)(prov + 0xb0);
        uint64_t asset = *(const uint64_t *)(uintptr_t)(GUEST_BASE + 0x18868e0ULL + (uint64_t)(handle & 0x1ffffu) * 8ULL);
        float authored_aspect = asset ? *(const float *)(uintptr_t)(asset + 4) : (16.0f / 9.0f);
        if (authored_aspect > 0.1f && screen_aspect > authored_aspect + 0.001f) {
            uint32_t *mode = (uint32_t *)(uintptr_t)(prov + 0xb4);
            saved_mode = *mode;
            if (saved_mode != 1u) {
                static int logged;
                if (!logged) {
                    logged = 1;
                    printf("lm3: NIS cutscene camera Hor+: authored %.4f, screen %.4f (mode %u -> 1)\n",
                           authored_aspect, screen_aspect, saved_mode);
                }
                *mode = 1u;
                forced = 1;
            }
        }
    }
    call_guest(c, GUEST_BASE + LM3_NIS_CAM_EVAL_FN_OFF);
    if (forced) *(uint32_t *)(uintptr_t)(prov + 0xb4) = saved_mode;
}

static void lm3_hook_nis_camera(float aspect) {
    if (aspect <= (16.0f / 9.0f) + 0.001f) return;
    uint64_t *slot = (uint64_t *)(uintptr_t)(GUEST_BASE + LM3_NIS_CAM_EVAL_VTABLE_OFF);
    if (*slot != GUEST_BASE + LM3_NIS_CAM_EVAL_FN_OFF) {
        printf("lm3: NIS camera Hor+: main+0x%llx is 0x%llx, not main+0x%llx: left alone\n",
               (unsigned long long)LM3_NIS_CAM_EVAL_VTABLE_OFF, (unsigned long long)*slot,
               (unsigned long long)LM3_NIS_CAM_EVAL_FN_OFF);
        return;
    }
    *slot = hostfn_address("lm3_nis_cam_eval", lm3_nis_cam_eval);
}

void lm3_image_options(void) {
    const char *e = getenv("RECOMPS_ASPECT");      /* gfx_options.c: aspect_ratio, when it is not 16:9 */
    float a = e ? (float)atof(e) : 0.0f;
    lm3_frame_rate_apply();
    if (a > 0.0f) set_const(0x13c96fc, 16.0f / 9.0f, a, "aspect_ratio, the screen's width / height");
    lm3_hook_nis_camera(a);
    lm3_hook_flashlight_morph_job();
    lm3_hook_skin_job();
    port_pages_ready();
    lm3_debug_boot();
}

void register_lm3_imports(void) {
    register_imports(lm3_imports, (int)(sizeof lm3_imports / sizeof lm3_imports[0]));
    static const ImportDef pad = {"_ZN2nn3hid12GetNpadStateEPNS0_16NpadFullKeyStateERKj", hid_GetNpadState_tick};
    if ((g_pad_state = import_lookup(pad.name))) register_imports(&pad, 1);
}
