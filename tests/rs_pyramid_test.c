/* runtime/rs_pyramid.h: every size of the game's dynamic resolution keeps its depth levels, and nothing else is caught.
 * clang -O2 -Wall -I runtime tests/rs_pyramid_test.c -o build/rs_pyramid_test */
#include <stdio.h>
#include "rs_pyramid.h"

static int bad;
static void check(const char *what, int ok) { if (!ok) { printf("FAILED: %s\n", what); bad = 1; } }

int main(void) {
    enum { F = RS_PYRAMID_FORMAT, R11G11B10F = 0x3f };
    static const int half[][2] = {{800, 448}, {720, 408}, {680, 384}, {640, 360}, {512, 288}};      /* of 1600x896 .. 1024x576 */
    for (unsigned i = 0; i < sizeof half / sizeof half[0]; i++) {
        int w = half[i][0], h = half[i][1];
        check("the 1/4 level", rs_pyramid_next(F, w, h, 0, F, w / 2, h / 2));
        check("the 1/8 level", rs_pyramid_next(F, w / 2, h / 2, 0, F, w / 4, h / 4));
    }
    check("an odd size rounded down", rs_pyramid_next(F, 280, 157, 0, F, 140, 78));
    check("an odd size rounded up", rs_pyramid_next(F, 280, 157, 0, F, 140, 79));
    check("fs1727: a UV, not the pixel position", !rs_pyramid_next(F, 640, 360, 1, F, 320, 180));
    check("fs1697: the blur chain's format", !rs_pyramid_next(R11G11B10F, 720, 408, 0, R11G11B10F, 360, 204));
    check("the target's format", !rs_pyramid_next(F, 720, 408, 0, R11G11B10F, 360, 204));
    check("the clouds' target is not half the image", !rs_pyramid_next(F, 720, 408, 0, F, 520, 360));
    check("the same size", !rs_pyramid_next(F, 720, 408, 0, F, 720, 408));
    check("two levels down", !rs_pyramid_next(F, 720, 408, 0, F, 180, 102));
    {
        /* [hotelluigi] issue 236: bloom pyramid cap above 1.0x */
        static const int docked[][2] = {{960, 540}, {480, 270}, {240, 135}, {120, 67}, {60, 33}};
        static const int handheld[][2] = {{640, 360}, {320, 180}, {160, 90}, {80, 45}, {40, 22}};
        static const int drs[][2] = {{864, 486}, {432, 243}, {216, 121}, {108, 60}, {54, 30}};
        for (unsigned i = 0; i < 5; i++) {
            int w = docked[i][0], h = docked[i][1];
            check("docked bloom target ok", rs_bloom_target_ok(RS_BLOOM_FORMAT, w, h, 1920, 1080));
            check("docked bloom same-size ping-pong", rs_bloom_next(RS_BLOOM_FORMAT, w, h, RS_BLOOM_FORMAT, w, h, 1920, 1080));
            if (i + 1 < 5) check("docked bloom downsample", rs_bloom_next(RS_BLOOM_FORMAT, w, h, RS_BLOOM_FORMAT, docked[i + 1][0], docked[i + 1][1], 1920, 1080));
        }
        for (unsigned i = 0; i < 5; i++) {
            int w = handheld[i][0], h = handheld[i][1];
            check("handheld bloom target ok", rs_bloom_target_ok(RS_BLOOM_FORMAT, w, h, 1280, 720));
            check("handheld bloom same-size ping-pong", rs_bloom_next(RS_BLOOM_FORMAT, w, h, RS_BLOOM_FORMAT, w, h, 1280, 720));
            if (i + 1 < 5) check("handheld bloom downsample", rs_bloom_next(RS_BLOOM_FORMAT, w, h, RS_BLOOM_FORMAT, handheld[i + 1][0], handheld[i + 1][1], 1280, 720));
        }
        for (unsigned i = 0; i < 5; i++) {
            int w = drs[i][0], h = drs[i][1];
            check("drs bloom target ok", rs_bloom_target_ok(RS_BLOOM_FORMAT, w, h, 1920, 1080));
            check("drs bloom same-size ping-pong", rs_bloom_next(RS_BLOOM_FORMAT, w, h, RS_BLOOM_FORMAT, w, h, 1920, 1080));
            if (i + 1 < 5) check("drs bloom downsample", rs_bloom_next(RS_BLOOM_FORMAT, w, h, RS_BLOOM_FORMAT, drs[i + 1][0], drs[i + 1][1], 1920, 1080));
        }
        check("reject full-size scene target", !rs_bloom_target_ok(RS_BLOOM_FORMAT, 1920, 1080, 1920, 1080));
        check("reject tonemap 0x38 format", !rs_bloom_target_ok(0x38, 960, 540, 1920, 1080));
        check("reject RGBA16F 0x29 format", !rs_bloom_target_ok(F, 960, 540, 1920, 1080));
        check("reject depth 0x35 format", !rs_bloom_target_ok(0x35, 960, 540, 1920, 1080));
        check("reject 4:1 jump", !rs_bloom_next(RS_BLOOM_FORMAT, 960, 540, RS_BLOOM_FORMAT, 240, 135, 1920, 1080));
        check("reject upsample step", !rs_bloom_next(RS_BLOOM_FORMAT, 60, 33, RS_BLOOM_FORMAT, 120, 67, 1920, 1080));
        check("reject wrong source format", !rs_bloom_next(F, 960, 540, RS_BLOOM_FORMAT, 480, 270, 1920, 1080));
    }
    if (!bad) printf("rs_pyramid: ok\n");
    return bad;
}
