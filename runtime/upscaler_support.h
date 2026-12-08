/* Which upscalers and frame generators this build runs on a GPU, by its PCI vendor ID: the one rule behind the in-game
 * panel's choices (pcmenu.c), the launcher's (launcher/src/app.cpp) and the backends' own refusals (nvn_vk_dlss.c,
 * nvn_vk_fsr4.c, nvn_vk_fg.c). Whether the vendor's files are present is separate: the launcher's Get buttons. */
#ifndef HL_UPSCALER_SUPPORT_H
#define HL_UPSCALER_SUPPORT_H

#include <string.h>

enum { HL_VENDOR_AMD = 0x1002, HL_VENDOR_NVIDIA = 0x10de, HL_VENDOR_INTEL = 0x8086 };
enum { HL_UPS_FSR3, HL_UPS_DLSS, HL_UPS_FSR4, HL_UPS_XESS };

/* the family of a graphics.ini upscaler value (off and fsr3*: FSR 3.1's own passes) */
static inline int hl_upscaler_family(const char *value) {
    if (!strncmp(value, "dlss", 4) || !strcmp(value, "dlaa")) return HL_UPS_DLSS;
    if (!strncmp(value, "fsr4", 4)) return HL_UPS_FSR4;
    if (!strncmp(value, "xess", 4)) return HL_UPS_XESS;
    return HL_UPS_FSR3;
}

static inline int hl_upscaler_family_runs(int family, unsigned vendor) {
    switch (family) {
#if defined(_WIN32) || defined(__linux__)
    case HL_UPS_DLSS: return vendor == HL_VENDOR_NVIDIA;      /* NVIDIA's NGX runtime: Windows and Linux */
#endif
#ifdef _WIN32
    case HL_UPS_FSR4: return vendor == HL_VENDOR_AMD;         /* AMD ships FSR 4 for Vulkan on Windows only */
    case HL_UPS_XESS: return 1;                               /* Intel's libxess.dll; DP4a on other GPUs */
#endif
    case HL_UPS_FSR3: return 1;
    default: return 0;
    }
}

static inline int hl_upscaler_runs(const char *value, unsigned vendor) { return hl_upscaler_family_runs(hl_upscaler_family(value), vendor); }

/* frame_generator = fsr | dlss */
static inline int hl_frame_generator_runs(const char *value, unsigned vendor) {
#ifdef _WIN32
    if (!strcmp(value, "dlss")) return vendor == HL_VENDOR_NVIDIA;    /* nvngx_dlssg.dll: RTX 40 or newer */
#endif
    return !strcmp(value, "fsr");      /* AMD's DLLs on Windows, their passes built in elsewhere (nvn_vk_fgn.c) */
}

/* a graphics.ini key and value this build offers on that GPU; keys other than these two are offered whole */
static inline int hl_option_runs(const char *key, const char *value, unsigned vendor) {
    if (!strcmp(key, "upscaler")) return hl_upscaler_runs(value, vendor);
    if (!strcmp(key, "frame_generator")) return hl_frame_generator_runs(value, vendor);
    return 1;
}

#endif
