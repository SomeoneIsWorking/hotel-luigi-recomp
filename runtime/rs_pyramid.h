/* [issue 93] B3's min/max depth pyramid at a resolution scale. fs5548 stores the 1/2 level (a storage image, so it stays at the
 * game's size: g_rs_keep), fs5550 halves it to 1/4 and 1/8, and fs2263, in a pass with no attachments that cannot be scaled,
 * gathers 2x2 texels of the 1/8 level for each 16-pixel tile to build the tile's light mask. On a scaled 1/8 level those texels
 * are a fraction of the tile (17 % at 2.4), so a foreground edge outside them is left out of the tile's depth range: black
 * corners and cut-out steps along it. The levels below a kept image must stay at the game's size as well.
 *
 * Is a draw from the kept image src into one colour target the next level? fs5550 alone passes: it addresses by pixel position,
 * so it has no inputs, and it works on RGBA16F. fs1727 (a radial mask) reads the same image through a UV, fs1697 (the blur
 * chain) starts from the kept R11G11B10F image, the clouds' targets are not half the image. One texel of play: an odd size
 * halves either way. */
#ifndef RS_PYRAMID_H
#define RS_PYRAMID_H
#include <stdlib.h>
#define RS_PYRAMID_FORMAT 0x29                     /* RGBA16F (tex_decode.h TEX_FMT_RGBA16F) */
static int rs_pyramid_next(int src_format, int src_w, int src_h, unsigned stage_inputs, int format, int w, int h) {
    return !stage_inputs && src_format == RS_PYRAMID_FORMAT && format == RS_PYRAMID_FORMAT && abs(w * 2 - src_w) <= 1 && abs(h * 2 - src_h) <= 1;
}
/* [hotelluigi] issue 236: LM3's bloom pyramid (960x540 -> 60x33 docked, 640x360 -> 40x22 handheld, R11G11B10F) runs
 * 4-tap box downsamples and 7-tap linear-filtered 13-tap Gaussian blurs using fixed game-resolution UV steps in CB3.
 * Scaling those targets above 1.0x makes the bilinear taps skip scaled texels, producing a plaid/grid halo around
 * bright lights. Keep bloom pyramid targets at game size when render scale > 1.0 (below 1.0 they still shrink). */
#define RS_BLOOM_FORMAT 0x3f
static int rs_bloom_target_ok(int format, int w, int h, int base_w, int base_h) {
    return format == RS_BLOOM_FORMAT && w > 0 && h > 0 && w <= base_w / 2 && h <= base_h / 2;
}
static int rs_bloom_next(int src_format, int src_w, int src_h, int dst_format, int dst_w, int dst_h, int base_w, int base_h) {
    if (src_format != RS_BLOOM_FORMAT || !rs_bloom_target_ok(dst_format, dst_w, dst_h, base_w, base_h)) return 0;
    return (dst_w == src_w && dst_h == src_h) || (abs(dst_w * 2 - src_w) <= 1 && abs(dst_h * 2 - src_h) <= 1);
}
#endif
