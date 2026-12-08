/* [hotelluigi] plan 0006: AMD FSR 3.1 frame generation without AMD's DLLs (off Windows). The FidelityFX SDK v1.1.4
 * optical flow and frame interpolation passes (third_party/ffx_fg, MIT) are compiled by our glslang and dispatched the
 * way nvn_vk_fsr.c runs AMD's upscaler. The host follows the SDK's ffx_opticalflow.cpp, ffx_frameinterpolation.cpp and
 * ffx-api's ffx_provider_framegeneration.cpp for constants, resources, clears and the order of the passes:
 *  - fga_prepare (fg_scene, inside fsr_run) is AMD's prepare: the scene's depth and vectors reconstructed and dilated;
 *  - fga_run (fg_make) is AMD's dispatch: optical flow on the HUD-less picture, then frame interpolation; AMD's inpainting
 *    pass puts the real frame's HUD back over the result.
 * The window picture is read and written through UNORM views (its sRGB-encoded values, AMD's transfer function 0).
 * Included at the end of nvn_vk.c after nvn_vk_fg.c (G, fg_say, fg_camera, fg_copy are its). */

static const char k_fgn_f0[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_callbacks_glsl.h"
, 0};
static const char k_fgn_f1[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_common.h"
, 0};
static const char k_fgn_f2[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid.h"
, 0};
static const char k_fgn_f3[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass.glsl"
, 0};
static const char k_fgn_f4[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_compute_inpainting_pyramid.h"
, 0};
static const char k_fgn_f5[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_compute_inpainting_pyramid_pass.glsl"
, 0};
static const char k_fgn_f6[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_disocclusion_mask.h"
, 0};
static const char k_fgn_f7[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_disocclusion_mask_pass.glsl"
, 0};
static const char k_fgn_f8[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_game_motion_vector_field.h"
, 0};
static const char k_fgn_f9[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_game_motion_vector_field_pass.glsl"
, 0};
static const char k_fgn_f10[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation.h"
, 0};
static const char k_fgn_f11[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_inpainting.h"
, 0};
static const char k_fgn_f12[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_inpainting_pass.glsl"
, 0};
static const char k_fgn_f13[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_optical_flow_vector_field.h"
, 0};
static const char k_fgn_f14[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_optical_flow_vector_field_pass.glsl"
, 0};
static const char k_fgn_f15[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_pass.glsl"
, 0};
static const char k_fgn_f16[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_reconstruct_and_dilate_pass.glsl"
, 0};
static const char k_fgn_f17[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_reconstruct_dilated_velocity_and_previous_depth.h"
, 0};
static const char k_fgn_f18[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_reconstruct_previous_depth.h"
, 0};
static const char k_fgn_f19[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_reconstruct_previous_depth_pass.glsl"
, 0};
static const char k_fgn_f20[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_resources.h"
, 0};
static const char k_fgn_f21[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_setup.h"
, 0};
static const char k_fgn_f22[] = {
#embed "third_party/ffx_fg/ffx_frameinterpolation_setup_pass.glsl"
, 0};
static const char k_fgn_f23[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_callbacks_glsl.h"
, 0};
static const char k_fgn_f24[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_common.h"
, 0};
static const char k_fgn_f25[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_compute_luminance_pyramid.h"
, 0};
static const char k_fgn_f26[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_compute_luminance_pyramid_pass.glsl"
, 0};
static const char k_fgn_f27[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_compute_optical_flow_advanced_pass_v5.glsl"
, 0};
static const char k_fgn_f28[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_compute_optical_flow_v5.h"
, 0};
static const char k_fgn_f29[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_compute_scd_divergence.h"
, 0};
static const char k_fgn_f30[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_compute_scd_divergence_pass.glsl"
, 0};
static const char k_fgn_f31[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_filter_optical_flow_pass_v5.glsl"
, 0};
static const char k_fgn_f32[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_filter_optical_flow_v5.h"
, 0};
static const char k_fgn_f33[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_generate_scd_histogram.h"
, 0};
static const char k_fgn_f34[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_generate_scd_histogram_pass.glsl"
, 0};
static const char k_fgn_f35[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_prepare_luma.h"
, 0};
static const char k_fgn_f36[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_prepare_luma_pass.glsl"
, 0};
static const char k_fgn_f37[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_resources.h"
, 0};
static const char k_fgn_f38[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_scale_optical_flow_advanced_pass_v5.glsl"
, 0};
static const char k_fgn_f39[] = {
#embed "third_party/ffx_fg/ffx_opticalflow_scale_optical_flow_advanced_v5.h"
, 0};
static const FsrFile k_fgn_files[] = {
 {"ffx_frameinterpolation_callbacks_glsl.h", k_fgn_f0}, {"ffx_frameinterpolation_common.h", k_fgn_f1}, 
{"ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid.h", k_fgn_f2}, 
{"ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass.glsl", k_fgn_f3}, {"ffx_frameinterpolation_compute_inpainting_pyramid.h", k_fgn_f4}, 
{"ffx_frameinterpolation_compute_inpainting_pyramid_pass.glsl", k_fgn_f5}, {"ffx_frameinterpolation_disocclusion_mask.h", k_fgn_f6}, 
{"ffx_frameinterpolation_disocclusion_mask_pass.glsl", k_fgn_f7}, {"ffx_frameinterpolation_game_motion_vector_field.h", k_fgn_f8}, 
{"ffx_frameinterpolation_game_motion_vector_field_pass.glsl", k_fgn_f9}, {"ffx_frameinterpolation.h", k_fgn_f10}, {"ffx_frameinterpolation_inpainting.h", 
k_fgn_f11}, {"ffx_frameinterpolation_inpainting_pass.glsl", k_fgn_f12}, {"ffx_frameinterpolation_optical_flow_vector_field.h", k_fgn_f13}, 
{"ffx_frameinterpolation_optical_flow_vector_field_pass.glsl", k_fgn_f14}, {"ffx_frameinterpolation_pass.glsl", k_fgn_f15}, 
{"ffx_frameinterpolation_reconstruct_and_dilate_pass.glsl", k_fgn_f16}, {"ffx_frameinterpolation_reconstruct_dilated_velocity_and_previous_depth.h", 
k_fgn_f17}, {"ffx_frameinterpolation_reconstruct_previous_depth.h", k_fgn_f18}, {"ffx_frameinterpolation_reconstruct_previous_depth_pass.glsl", k_fgn_f19}, 
{"ffx_frameinterpolation_resources.h", k_fgn_f20}, {"ffx_frameinterpolation_setup.h", k_fgn_f21}, {"ffx_frameinterpolation_setup_pass.glsl", k_fgn_f22}, 
{"ffx_opticalflow_callbacks_glsl.h", k_fgn_f23}, {"ffx_opticalflow_common.h", k_fgn_f24}, {"ffx_opticalflow_compute_luminance_pyramid.h", k_fgn_f25}, 
{"ffx_opticalflow_compute_luminance_pyramid_pass.glsl", k_fgn_f26}, {"ffx_opticalflow_compute_optical_flow_advanced_pass_v5.glsl", k_fgn_f27}, 
{"ffx_opticalflow_compute_optical_flow_v5.h", k_fgn_f28}, {"ffx_opticalflow_compute_scd_divergence.h", k_fgn_f29}, 
{"ffx_opticalflow_compute_scd_divergence_pass.glsl", k_fgn_f30}, {"ffx_opticalflow_filter_optical_flow_pass_v5.glsl", k_fgn_f31}, 
{"ffx_opticalflow_filter_optical_flow_v5.h", k_fgn_f32}, {"ffx_opticalflow_generate_scd_histogram.h", k_fgn_f33}, 
{"ffx_opticalflow_generate_scd_histogram_pass.glsl", k_fgn_f34}, {"ffx_opticalflow_prepare_luma.h", k_fgn_f35}, {"ffx_opticalflow_prepare_luma_pass.glsl", 
k_fgn_f36}, {"ffx_opticalflow_resources.h", k_fgn_f37}, {"ffx_opticalflow_scale_optical_flow_advanced_pass_v5.glsl", k_fgn_f38}, 
{"ffx_opticalflow_scale_optical_flow_advanced_v5.h", k_fgn_f39},
};
/* AMD's permutation: vectors at the scene's size without jitter, depth 0 near / 1 far, LDR colour; the base arguments of
 * CMakeCompileOpticalflowShaders.txt and CMakeCompileFrameinterpolationShaders.txt */
static const char k_fgn_defs[] =
    "#define FFX_GPU 1\n#define FFX_GLSL 1\n#define FFX_HALF 0\n#define FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT 0\n"
    "#define FFX_FRAMEINTERPOLATION_OPTION_UPSAMPLE_SAMPLERS_USE_DATA_HALF 0\n#define FFX_FRAMEINTERPOLATION_OPTION_ACCUMULATE_SAMPLERS_USE_DATA_HALF 0\n"
    "#define FFX_FRAMEINTERPOLATION_OPTION_REPROJECT_SAMPLERS_USE_DATA_HALF 1\n#define FFX_FRAMEINTERPOLATION_OPTION_POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF 0\n"
    "#define FFX_FRAMEINTERPOLATION_OPTION_UPSAMPLE_USE_LANCZOS_TYPE 2\n#define FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS 1\n"
    "#define FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS 0\n#define FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH 0\n";
static const FsrSrc k_fgn_src = {k_fgn_files, sizeof k_fgn_files / sizeof k_fgn_files[0], k_fgn_defs, &k_fsr_src};      /* ffx_core*.h and ffx_spd.h: third_party/fsr3's */

/* AMD's OpticalflowConstants (ffx_opticalflow_private.h), the std140 block cbOF */
typedef struct { int32_t lumaSize[2]; uint32_t level, levelCount; int32_t frameIndex; uint32_t transfer; float minMaxLuminance[2]; } FgnOfConst;
/* AMD's FrameInterpolationConstants (ffx_frameinterpolation_private.h), the std140 block cbFI */
typedef struct {
    int32_t renderSize[2], displaySize[2]; float displaySizeRcp[2], cameraNear, cameraFar; int32_t upscalerTargetSize[2], mode, reset;
    float deviceToViewDepth[4], deltaTime; int32_t hudLess, distortionFieldSize[2]; float opticalFlowScale[2]; int32_t opticalFlowBlockSize; uint32_t dispatchFlags;
    int32_t maxRenderSize[2], opticalFlowHalfResMode, numInstances, rectBase[2], rectSize[2]; float debugBarColor[3]; uint32_t transfer;
    float minMaxLuminance[2], tanHalfFov, pad, jitter[2], motionVectorScale[2];
} FgnFiConst;

/* the passes; bindings as AMD's pass files define them (K_SB: FI's counters, a storage buffer) */
enum { K_SB = K_CB + 1 };
enum { N_LUMA, N_PYR, N_HIST, N_DIV, N_SEARCH, N_FILTER, N_SCALE, N_RECON, N_SETUP, N_RPREV, N_GMV, N_GPYR, N_OFV, N_DISOCC, N_INTERP, N_IPYR, N_INPAINT, N_N };
typedef struct { const char *file; uint8_t n, smp; struct { uint8_t b, k; } b[18]; } FgnPass;
#define S_(b) {b, K_SRV}
#define U_(b) {b, K_UAV}
#define C_(b) {b, K_CB}
#define B_(b) {b, K_SB}
#define U13_(b) U_(b), U_(b + 1), U_(b + 2), U_(b + 3), U_(b + 4), U_(b + 5), U_(b + 6), U_(b + 7), U_(b + 8), U_(b + 9), U_(b + 10), U_(b + 11), U_(b + 12)
static const FgnPass k_fgn_pass[N_N] = {      /* smp: AMD's s_LinearClamp at 1000 (every frame interpolation pass declares it) */
    {"ffx_opticalflow_prepare_luma_pass.glsl", 3, 0, {S_(0), U_(1), C_(2)}},
    {"ffx_opticalflow_compute_luminance_pyramid_pass.glsl", 9, 0, {U_(0), U_(1), U_(2), U_(3), U_(4), U_(5), U_(6), C_(7), C_(8)}},
    {"ffx_opticalflow_generate_scd_histogram_pass.glsl", 3, 0, {S_(0), U_(1), C_(2)}},
    {"ffx_opticalflow_compute_scd_divergence_pass.glsl", 5, 0, {U_(0), U_(1), U_(2), U_(3), C_(4)}},
    {"ffx_opticalflow_compute_optical_flow_advanced_pass_v5.glsl", 5, 0, {S_(0), S_(1), U_(2), U_(3), C_(4)}},
    {"ffx_opticalflow_filter_optical_flow_pass_v5.glsl", 3, 0, {S_(0), U_(1), C_(2)}},
    {"ffx_opticalflow_scale_optical_flow_advanced_pass_v5.glsl", 6, 0, {S_(0), S_(1), S_(2), U_(3), U_(4), C_(5)}},
    {"ffx_frameinterpolation_reconstruct_and_dilate_pass.glsl", 6, 1, {S_(0), S_(1), U_(2), U_(3), U_(4), C_(5)}},
    {"ffx_frameinterpolation_setup_pass.glsl", 8, 1, {S_(0), U_(1), U_(2), U_(3), U_(4), U_(5), B_(6), C_(7)}},
    {"ffx_frameinterpolation_reconstruct_previous_depth_pass.glsl", 6, 1, {S_(0), S_(1), S_(2), S_(3), U_(4), C_(5)}},
    {"ffx_frameinterpolation_game_motion_vector_field_pass.glsl", 8, 1, {S_(0), S_(1), S_(2), S_(3), S_(4), U_(5), U_(6), C_(7)}},
    {"ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass.glsl", 18, 1, {S_(0), S_(1), B_(2), U13_(3), C_(16), C_(17)}},
    {"ffx_frameinterpolation_optical_flow_vector_field_pass.glsl", 8, 1, {S_(0), S_(1), S_(2), S_(3), S_(4), U_(6), U_(7), C_(8)}},
    {"ffx_frameinterpolation_disocclusion_mask_pass.glsl", 9, 1, {S_(0), S_(1), S_(2), S_(3), S_(4), S_(5), S_(6), U_(7), C_(8)}},
    {"ffx_frameinterpolation_pass.glsl", 11, 1, {S_(0), S_(1), S_(2), S_(3), S_(4), S_(5), S_(6), S_(7), B_(8), U_(9), C_(10)}},
    {"ffx_frameinterpolation_compute_inpainting_pyramid_pass.glsl", 17, 1, {S_(0), B_(1), U13_(2), C_(15), C_(16)}},
    {"ffx_frameinterpolation_inpainting_pass.glsl", 6, 1, {S_(0), S_(1), S_(2), S_(3), U_(7), C_(8)}},
};
#undef S_
#undef U_
#undef C_
#undef B_
#undef U13_

static struct {
    int ok;                                        /* 0 not tried, 1 ready, -1 off (logged once) */
    VkPipeline pipe[N_N]; VkPipelineLayout pl[N_N]; VkDescriptorSetLayout dl[N_N];
    int dw, dh, rw, rh; VkFormat fmt, rf;          /* the window picture's size and format, the largest scene; rf: the format it is read and written in */
    FImg oin[2][7], of[2][7], hist, phist, temp, ofv, scd;      /* optical flow: luma pyramids, flow pyramids (this frame's and the last), scene change detection */
    FImg ddepth, dmv, rprev, rint, gmx, gmy, omx, omy, pyr, dis, dist, prev, frame;      /* frame interpolation; frame: the window picture copied */
    VkImageView pyr_lvl[13];
    VkBuffer cnt; VMem cnt_mem;                    /* AMD's FI_Counters */
    FgnOfConst oc; FgnFiConst k; int of_first; uint32_t of_index; uint64_t prev_id, dispatches;
    LONG64 prep; int srw, srh; float zn, zf, fov, dt;      /* what the prepare of F.frame = prep was given */
} GN;
typedef struct { VkImageView v; VkImageLayout l; VkBuffer b; uint32_t off; } FgnRes;      /* an image view (layout 0: GENERAL) or a buffer at off */
static FgnRes fgn_v(VkImageView v) { FgnRes r = {v, VK_IMAGE_LAYOUT_GENERAL, VK_NULL_HANDLE, 0}; return r; }
static FgnRes fgn_cb(uint32_t off) { FgnRes r = {VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED, F.ubo, off}; return r; }
static FgnRes fgn_cnt(void) { FgnRes r = {VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED, GN.cnt, 0}; return r; }

static void fgn_off(const char *why) { if (GN.ok >= 0) printf("nvn_vk_fg: FSR frame generation is off: %s\n", why); GN.ok = -1; }
static const VkFormat k_fgn_formats[] = {VK_FORMAT_R8_UINT, VK_FORMAT_R16G16_SINT, VK_FORMAT_R32_UINT, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R16G16B16A16_SFLOAT};
static const char *fgn_unable(void) {             /* what the device lacks beyond FSR's needs (fsr_unable), NULL when nothing */
    if (!D.f2.features.shaderStorageImageReadWithoutFormat) return "the device has no shaderStorageImageReadWithoutFormat";
    if (D.sg_known && !(D.sg_stages & VK_SHADER_STAGE_COMPUTE_BIT)) return "the device has no subgroup operations in compute shaders";
    for (size_t i = 0; i < sizeof k_fgn_formats / sizeof k_fgn_formats[0]; i++)
        if (!fmt_supported(k_fgn_formats[i], VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) return "a format the passes write (R8_UINT, R16G16_SINT, R32_UINT, R32_SFLOAT, R16G16_SFLOAT, R8G8_UNORM, RGBA16F) has no storage images";
    return NULL;
}
static int fgn_setup(void) {                       /* render thread, once: the 17 pipelines */
    LONG64 t0 = tk();
    for (int p = 0; p < N_N; p++) {
        VkDescriptorSetLayoutBinding lb[19];
        int n = 0;
        for (int i = 0; i < k_fgn_pass[p].n; i++) {
            int k = k_fgn_pass[p].b[i].k;
            VkDescriptorSetLayoutBinding b = {k_fgn_pass[p].b[i].b, k == K_SRV ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : k == K_UAV ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : k == K_CB ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL};
            lb[n++] = b;
        }
        if (k_fgn_pass[p].smp) { VkDescriptorSetLayoutBinding b = {1000u, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL}; lb[n++] = b; }
        FsrStr src = {0};
        fsr_emit(&src, &k_fgn_src, k_fgn_pass[p].file, 1);
        char what[112]; snprintf(what, sizeof what, "FSR frame generation pass %s", k_fgn_pass[p].file);
        const char *why = fsr_pipeline(lb, n, src.p, what, &GN.dl[p], &GN.pl[p], &GN.pipe[p]);
        free(src.p);
        if (why) { fgn_off(why); return 0; }
    }
    GN.cnt = vbuf_new(256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &GN.cnt_mem);
    memset(GN.cnt_mem.map, 0, 256);
    LARGE_INTEGER fq; QueryPerformanceFrequency(&fq);
    printf("nvn_vk_fg: FSR frame generation from AMD's GLSL: %d compute pipelines, %.0f ms\n", (int)N_N, (double)(tk() - t0) * 1000.0 / (double)fq.QuadPart);
    GN.ok = 1;
    return 1;
}
static void fgn_free(void) {
    FImg *all[] = {&GN.hist, &GN.phist, &GN.temp, &GN.ofv, &GN.scd, &GN.ddepth, &GN.dmv, &GN.rprev, &GN.rint, &GN.gmx, &GN.gmy, &GN.omx, &GN.omy, &GN.pyr, &GN.dis, &GN.dist, &GN.prev, &GN.frame};
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) if (all[i]->vt) { vt_garbage(all[i]->vt); memset(all[i], 0, sizeof *all[i]); }
    for (int a = 0; a < 2; a++) for (int l = 0; l < 7; l++) {
        if (GN.oin[a][l].vt) vt_garbage(GN.oin[a][l].vt);
        if (GN.of[a][l].vt) vt_garbage(GN.of[a][l].vt);
    }
    memset(GN.oin, 0, sizeof GN.oin); memset(GN.of, 0, sizeof GN.of);
}
/* the images for the window picture (G.w, G.h, G.fmt) and scenes up to rw x rh (ffxOpticalflowContextCreate, frameinterpolationCreate) */
static int fgn_size(int rw, int rh) {
    VkFormat rf = G.ufmt ? G.ufmt : G.fmt;
    if (!G.ufmt && !fmt_supported(G.fmt, VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT)) { fgn_off("the window picture's format has no storage view"); return 0; }
    if (rw < GN.rw) rw = GN.rw;
    if (rh < GN.rh) rh = GN.rh;
    fgn_free();
    int w = G.w, h = G.h, fw = (w + 7) / 8, fh = (h + 7) / 8;
    for (int a = 0; a < 2; a++) for (int l = 0; l < 7; l++) {
        int lw = w >> l, lh = h >> l;
        fsr_img(&GN.oin[a][l], VK_FORMAT_R8_UINT, lw > 0 ? lw : 1, lh > 0 ? lh : 1, 1, 1);
        fsr_img(&GN.of[a][l], VK_FORMAT_R16G16_SINT, fw, fh, 1, 1);
        if (l < 6) { fw = (fw + 1) / 2; fh = (fh + 1) / 2; }
    }
    fsr_img(&GN.hist, VK_FORMAT_R32_UINT, 256 * 9, 1, 1, 1);      /* 256 bins, 3 x 3 histograms */
    fsr_img(&GN.phist, VK_FORMAT_R32_SFLOAT, 256 * 9, 1, 1, 1);
    fsr_img(&GN.temp, VK_FORMAT_R32_UINT, 3, 1, 1, 1);
    fsr_img(&GN.ofv, VK_FORMAT_R16G16_SINT, (w + 7) / 8, (h + 7) / 8, 1, 1);
    fsr_img(&GN.scd, VK_FORMAT_R32_UINT, 3, 1, 1, 1);
    fsr_img(&GN.ddepth, VK_FORMAT_R32_SFLOAT, rw, rh, 1, 1);
    fsr_img(&GN.dmv, VK_FORMAT_R16G16_SFLOAT, rw, rh, 1, 1);
    fsr_img(&GN.rprev, VK_FORMAT_R32_UINT, rw, rh, 1, 1);
    fsr_img(&GN.rint, VK_FORMAT_R32_UINT, rw, rh, 1, 1);
    fsr_img(&GN.gmx, VK_FORMAT_R32_UINT, rw, rh, 1, 1);
    fsr_img(&GN.gmy, VK_FORMAT_R32_UINT, rw, rh, 1, 1);
    fsr_img(&GN.omx, VK_FORMAT_R32_UINT, rw, rh, 1, 1);
    fsr_img(&GN.omy, VK_FORMAT_R32_UINT, rw, rh, 1, 1);
    fsr_img(&GN.dis, VK_FORMAT_R8G8_UNORM, rw, rh, 1, 1);
    fsr_img(&GN.dist, VK_FORMAT_R8G8_UNORM, 1, 1, 1, 1);      /* AMD's default distortion field: none */
    {   int pw = w / 2, ph = h / 2, m = pw > ph ? pw : ph, lv = 1;      /* AMD's mip count 0: the whole chain */
        while (m > 1) { m >>= 1; lv++; }
        fsr_img(&GN.pyr, VK_FORMAT_R16G16B16A16_SFLOAT, pw, ph, lv, 1);
        for (int l = 0; l < 13; l++) GN.pyr_lvl[l] = l < 6 && l < lv ? GN.pyr.lvl[l] : l < lv ? fsr_view(GN.pyr.vt, l, 1) : GN.pyr_lvl[l - 1];      /* levels past the chain: SPD stops before them */
    }
    fsr_img(&GN.prev, rf, w, h, 1, 0);
    fsr_img(&GN.frame, rf, w, h, 1, 0);
    {   VkClearColorValue z; memset(&z, 0, sizeof z);
        FImg *all[] = {&GN.hist, &GN.phist, &GN.temp, &GN.ofv, &GN.scd, &GN.ddepth, &GN.dmv, &GN.rprev, &GN.rint, &GN.gmx, &GN.gmy, &GN.omx, &GN.omy, &GN.pyr, &GN.dis, &GN.dist, &GN.prev, &GN.frame};
        for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) fsr_clear_vt(all[i]->vt, &z);
        for (int a = 0; a < 2; a++) for (int l = 0; l < 7; l++) { fsr_clear_vt(GN.oin[a][l].vt, &z); fsr_clear_vt(GN.of[a][l].vt, &z); }
        fsr_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
    }
    memset(&GN.oc, 0, sizeof GN.oc); memset(&GN.k, 0, sizeof GN.k);
    GN.oc.lumaSize[0] = w; GN.oc.lumaSize[1] = h;
    GN.k.maxRenderSize[0] = rw; GN.k.maxRenderSize[1] = rh;
    GN.k.displaySize[0] = w; GN.k.displaySize[1] = h; GN.k.displaySizeRcp[0] = 1.0f / (float)w; GN.k.displaySizeRcp[1] = 1.0f / (float)h;
    GN.k.rectSize[0] = w; GN.k.rectSize[1] = h;
    GN.of_first = 1; GN.of_index = 0; GN.dispatches = 0; GN.prep = 0;
    GN.dw = w; GN.dh = h; GN.fmt = G.fmt; GN.rf = rf; GN.rw = rw; GN.rh = rh;
    printf("nvn_vk_fg: FSR frame generation (AMD's GLSL) ready: pictures of %dx%d (Vulkan format %d, read and written as %d), scenes up to %dx%d\n", w, h, (int)G.fmt, (int)rf, rw, rh);
    return 1;
}
static int fgn_ready(int rw, int rh) {
    if (GN.ok < 0 || !G.w) return 0;
    if (!GN.ok) {
        const char *why = fgn_unable();
        if (why) { fgn_off(why); return 0; }
        if (!fgn_setup()) return 0;
    }
    if (GN.dw != G.w || GN.dh != G.h || GN.fmt != G.fmt || rw > GN.rw || rh > GN.rh) return fgn_size(rw, rh);
    return 1;
}
static void fgn_dispatch(int p, const FgnRes *r, uint32_t gx, uint32_t gy, uint32_t gz) {
    VkWriteDescriptorSet w[19]; VkDescriptorImageInfo ii[19]; VkDescriptorBufferInfo bi[19];
    const FgnPass *ps = &k_fgn_pass[p];
    int n = 0;
    for (int i = 0; i < ps->n; i++, n++) {
        int k = ps->b[i].k;
        memset(&w[n], 0, sizeof w[n]);
        w[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[n].dstBinding = ps->b[i].b; w[n].descriptorCount = 1;
        if (k == K_CB || k == K_SB) {
            bi[n].buffer = r[i].b; bi[n].offset = r[i].off; bi[n].range = k == K_CB ? 256 : VK_WHOLE_SIZE;      /* each block has 256 bytes of its own (fsr_ubo) */
            w[n].descriptorType = k == K_CB ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[n].pBufferInfo = &bi[n];
        } else {
            ii[n].sampler = VK_NULL_HANDLE; ii[n].imageView = r[i].v; ii[n].imageLayout = r[i].l;
            w[n].descriptorType = k == K_SRV ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; w[n].pImageInfo = &ii[n];
        }
    }
    if (ps->smp) {
        memset(&w[n], 0, sizeof w[n]); memset(&ii[n], 0, sizeof ii[n]);
        ii[n].sampler = F.smp[1];                  /* linear, clamped: AMD's FFX_FILTER_TYPE_MINMAGMIP_LINEAR */
        w[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[n].dstBinding = 1000u; w[n].descriptorCount = 1; w[n].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER; w[n].pImageInfo = &ii[n];
        n++;
    }
    fsr_push(GN.pipe[p], GN.pl[p], w, n, 0x100u + (uint64_t)p, gx, gy, gz);
}
static void fgn_far(VTex *vt) {                    /* 1.0f as bits: the farthest depth, before the atomic minimum (AMD's float clear of a uint image) */
    VkClearColorValue c; memset(&c, 0, sizeof c); c.uint32[0] = c.uint32[1] = c.uint32[2] = c.uint32[3] = 0x3f800000u;
    fsr_clear_vt(vt, &c);
    fsr_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
}
static uint32_t fgn_spd(int w, int h, int mips, uint32_t *gx, uint32_t *gy) {      /* ffxSpdSetup over the whole rect: its constants staged; mips < 0: from the size */
    uint32_t c[8] = {0}, m = (uint32_t)(w > h ? w : h), lv = 0;
    *gx = (uint32_t)(w - 1) / 64 + 1; *gy = (uint32_t)(h - 1) / 64 + 1;
    while (m >>= 1) lv++;
    c[0] = mips >= 0 ? (uint32_t)mips : lv > 12 ? 12 : lv; c[1] = *gx * *gy; c[4] = c[1];      /* (optical flow's block has the count twice) */
    return fsr_ubo(c, sizeof c);
}

/* fg_scene (inside fsr_run, the scene's depth read-only, the vectors written): ffxFrameInterpolationPrepare */
static void fga_prepare(VTex *vd, int w, int h, int reset) {
    (void)vd; (void)reset;                         /* (AMD's prepare takes no reset; the depth is fsr_run's view of it) */
    if (!fgn_ready(w, h)) return;
    VTex *mv = F.img[FI_MV].vt;
    G.id++;
    GN.k.renderSize[0] = w; GN.k.renderSize[1] = h;
    GN.k.jitter[0] = F.k.jitterOffset[0]; GN.k.jitter[1] = F.k.jitterOffset[1];
    GN.k.motionVectorScale[0] = GN.k.motionVectorScale[1] = 1.0f;      /* ours are in UV already */
    uint32_t cb = fsr_ubo(&GN.k, sizeof GN.k);
    vt_layout(mv, VK_IMAGE_LAYOUT_GENERAL);
    fgn_far(GN.rprev.vt);
    FgnRes r[6] = {fgn_v(F.img[FI_MV].all), fgn_v(F.depth_view), fgn_v(GN.rprev.lvl[0]), fgn_v(GN.dmv.lvl[0]), fgn_v(GN.ddepth.lvl[0]), fgn_cb(cb)};
    r[1].l = F.depth_layout;
    fgn_dispatch(N_RECON, r, (uint32_t)(w + 7) / 8, (uint32_t)(h + 7) / 8, 1);
    GN.prep = F.frame; GN.srw = w; GN.srh = h; GN.dt = F.k.deltaTime * 1000.0f;
    fg_camera(&GN.zn, &GN.zf, &GN.fov);
}
/* ffxOpticalflowContextDispatch on `color` (the HUD-less picture): the flow into GN.ofv, scene change into GN.scd */
static void fgn_flow(VkImageView color, int reset) {
    int w = GN.dw, h = GN.dh, first = reset || GN.of_first, odd = (int)(GN.of_index & 1), a = odd, b = !odd;
    GN.of_first = 0;
    GN.oc.frameIndex = first ? 0 : GN.oc.frameIndex + 1;
    GN.oc.transfer = 0; GN.oc.minMaxLuminance[0] = 0.0f; GN.oc.minMaxLuminance[1] = 200.0f;      /* as fga_run hands AMD's DLLs */
    if (first) {
        VkClearColorValue z; memset(&z, 0, sizeof z);
        fsr_clear_vt(GN.temp.vt, &z); fsr_clear_vt(GN.scd.vt, &z); fsr_clear_vt(GN.hist.vt, &z); fsr_clear_vt(GN.phist.vt, &z);
        for (int i = 0; i < 2; i++) for (int l = 0; l < 7; l++) fsr_clear_vt(GN.oin[i][l].vt, &z);
        fsr_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    }
    uint32_t gx, gy, spd = fgn_spd(w, h, 4, &gx, &gy), cb = fsr_ubo(&GN.oc, sizeof GN.oc);
    {   FgnRes r[3] = {fgn_v(color), fgn_v(GN.oin[a][0].lvl[0]), fgn_cb(cb)};
        fgn_dispatch(N_LUMA, r, (uint32_t)(((w + 1) / 2 + 15) / 16), (uint32_t)(((h + 1) / 2 + 15) / 16), 1); }
    {   FgnRes r[9];
        for (int l = 0; l < 7; l++) r[l] = fgn_v(GN.oin[a][l].lvl[0]);
        r[7] = fgn_cb(cb); r[8] = fgn_cb(spd);
        fgn_dispatch(N_PYR, r, gx, gy, 1); }
    {   FgnRes r[3] = {fgn_v(GN.oin[a][0].lvl[0]), fgn_v(GN.hist.lvl[0]), fgn_cb(cb)};
        fgn_dispatch(N_HIST, r, (uint32_t)(((w / 4) / 3 + 31) / 32), 16, 9); }
    {   FgnRes r[5] = {fgn_v(GN.hist.lvl[0]), fgn_v(GN.phist.lvl[0]), fgn_v(GN.temp.lvl[0]), fgn_v(GN.scd.lvl[0]), fgn_cb(cb)};
        fgn_dispatch(N_DIV, r, 9, 3, 1); }
    int fw[7], fh[7];
    fw[0] = (w + 7) / 8; fh[0] = (h + 7) / 8;
    for (int l = 1; l < 7; l++) { fw[l] = (fw[l - 1] + 1) / 2; fh[l] = (fh[l - 1] + 1) / 2; }
    for (int l = 6; l >= 0; l--) {                 /* coarse to fine: search, filter, scale up into the next level */
        int fa = odd != (l & 1), fb = !fa, lw = w >> l > 1 ? w >> l : 1, lh = h >> l > 1 ? h >> l : 1;
        GN.oc.level = (uint32_t)l; GN.oc.levelCount = 7;
        cb = fsr_ubo(&GN.oc, sizeof GN.oc);
        {   FgnRes r[5] = {fgn_v(GN.oin[a][l].lvl[0]), fgn_v(GN.oin[b][l].lvl[0]), fgn_v(GN.of[fa][l].lvl[0]), fgn_v(GN.scd.lvl[0]), fgn_cb(cb)};
            fgn_dispatch(N_SEARCH, r, (uint32_t)(((lw + 3) / 4 * 16 + 63) / 64), (uint32_t)((lh + 15) / 16), 1); }
        {   FgnRes r[3] = {fgn_v(GN.of[fa][l].lvl[0]), fgn_v(l ? GN.of[fb][l].lvl[0] : GN.ofv.lvl[0]), fgn_cb(cb)};
            fgn_dispatch(N_FILTER, r, (uint32_t)((fw[l] + 15) / 16), (uint32_t)((fh[l] + 3) / 4), 1); }
        if (l > 0) {
            FgnRes r[6] = {fgn_v(GN.oin[a][l].lvl[0]), fgn_v(GN.oin[b][l].lvl[0]), fgn_v(GN.of[fb][l].lvl[0]), fgn_v(GN.of[fb][l - 1].lvl[0]), fgn_v(GN.scd.lvl[0]), fgn_cb(cb)};
            fgn_dispatch(N_SCALE, r, (uint32_t)((fw[l - 1] + 3) / 4), (uint32_t)((fh[l - 1] + 3) / 4), 1);
        }
    }
    GN.of_index = (GN.of_index + 1) % 16;
}
/* ffxFrameInterpolationDispatch: the picture between the last frame and this one into `outv`. present: the finished
 * frame; cur: the frame interpolated from (HUD-less, or the frame itself) */
static void fgn_interpolate(VkImageView present, VkImageView cur, VkImageView outv, int hud, int reset) {
    int w = GN.dw, h = GN.dh, rw = GN.srw, rh = GN.srh;
    int rs = !GN.dispatches || reset || G.id < GN.prev_id || G.id - GN.prev_id > 1;      /* a frame ID that went back or skipped one resets as AMD's does */
    GN.prev_id = G.id; GN.dispatches++;
    FgnFiConst *k = &GN.k;
    k->renderSize[0] = rw; k->renderSize[1] = rh; k->upscalerTargetSize[0] = w; k->upscalerTargetSize[1] = h;
    k->mode = 0; k->reset = rs; k->deltaTime = GN.dt; k->hudLess = hud;
    k->opticalFlowScale[0] = 1.0f / (float)w; k->opticalFlowScale[1] = 1.0f / (float)h; k->opticalFlowBlockSize = 8; k->dispatchFlags = 0;
    k->cameraNear = GN.zn; k->cameraFar = GN.zf; k->transfer = 0; k->minMaxLuminance[0] = 0.0f; k->minMaxLuminance[1] = 200.0f;
    k->distortionFieldSize[0] = k->distortionFieldSize[1] = 1;
    {   float asp = (float)rw / (float)rh, mn = GN.zn < GN.zf ? GN.zn : GN.zf, mx = GN.zn < GN.zf ? GN.zf : GN.zn, q = mx / (mn - mx), cot = cosf(0.5f * GN.fov) / sinf(0.5f * GN.fov);
        k->tanHalfFov = tanf(0.5f * GN.fov) * asp;      /* the horizontal angle's */
        k->deviceToViewDepth[0] = -q; k->deviceToViewDepth[1] = q * mn; k->deviceToViewDepth[2] = asp / cot; k->deviceToViewDepth[3] = 1.0f / cot;      /* setupDeviceDepthToViewSpaceDepthParams, not inverted, not infinite */
    }
    uint32_t cb = fsr_ubo(k, sizeof *k), gx, gy;
    uint32_t rx = (uint32_t)(rw + 7) / 8, ry = (uint32_t)(rh + 7) / 8, dx = (uint32_t)(w + 7) / 8, dy = (uint32_t)(h + 7) / 8;
    FgnRes scd = fgn_v(GN.scd.lvl[0]), gmx = fgn_v(GN.gmx.lvl[0]), gmy = fgn_v(GN.gmy.lvl[0]), omx = fgn_v(GN.omx.lvl[0]), omy = fgn_v(GN.omy.lvl[0]);
    FgnRes dmv = fgn_v(GN.dmv.lvl[0]), ddepth = fgn_v(GN.ddepth.lvl[0]), dist = fgn_v(GN.dist.lvl[0]), prev = fgn_v(GN.prev.lvl[0]), src = fgn_v(cur), pyr = fgn_v(GN.pyr.all);
    {   FgnRes r[8] = {scd, gmx, gmy, omx, omy, fgn_v(GN.dis.lvl[0]), fgn_cnt(), fgn_cb(cb)};
        fgn_dispatch(N_SETUP, r, rx, ry, 1); }
    if (!rs) {                                     /* AMD's preparation passes */
        fgn_far(GN.rint.vt);
        {   FgnRes r[6] = {dmv, ddepth, src, dist, fgn_v(GN.rint.lvl[0]), fgn_cb(cb)};
            fgn_dispatch(N_RPREV, r, rx, ry, 1); }
        {   FgnRes r[8] = {dmv, ddepth, prev, src, dist, gmx, gmy, fgn_cb(cb)};
            fgn_dispatch(N_GMV, r, rx, ry, 1); }
        {   FgnRes r[18];
            uint32_t spd = fgn_spd(rw, rh, -1, &gx, &gy);
            r[0] = gmx; r[1] = gmy; r[2] = fgn_cnt();
            for (int l = 0; l < 13; l++) r[3 + l] = fgn_v(GN.pyr_lvl[l]);
            r[16] = fgn_cb(cb); r[17] = fgn_cb(spd);
            fgn_dispatch(N_GPYR, r, gx, gy, 1); }
        {   FgnRes r[8] = {fgn_v(GN.ofv.lvl[0]), scd, ddepth, prev, src, omx, omy, fgn_cb(cb)};      /* r[1]: AMD's confidence, never given (its value is not used): any uint image */
            fgn_dispatch(N_OFV, r, (uint32_t)((float)w / 8.0f + 7.0f) / 8, (uint32_t)((float)h / 8.0f + 7.0f) / 8, 1); }
        {   FgnRes r[9] = {gmx, gmy, fgn_v(GN.rprev.lvl[0]), ddepth, fgn_v(GN.rint.lvl[0]), pyr, dist, fgn_v(GN.dis.lvl[0]), fgn_cb(cb)};
            fgn_dispatch(N_DISOCC, r, rx, ry, 1); }
    }
    {   FgnRes r[11] = {gmx, gmy, omx, omy, prev, src, fgn_v(GN.dis.lvl[0]), pyr, fgn_cnt(), fgn_v(outv), fgn_cb(cb)};
        fgn_dispatch(N_INTERP, r, dx, dy, 1); }
    {   FgnRes r[17];
        uint32_t spd = fgn_spd(w, h, -1, &gx, &gy);
        r[0] = fgn_v(outv); r[1] = fgn_cnt();
        for (int l = 0; l < 13; l++) r[2 + l] = fgn_v(GN.pyr_lvl[l]);
        r[15] = fgn_cb(cb); r[16] = fgn_cb(spd);
        fgn_dispatch(N_IPYR, r, gx, gy, 1); }
    {   FgnRes r[6] = {scd, pyr, fgn_v(present), src, fgn_v(outv), fgn_cb(cb)};
        fgn_dispatch(N_INPAINT, r, dx, dy, 1); }
}
/* fg_make: the picture between the last frame and `vt` into `out`. 0 = none. */
static int fga_run(VTex *vt, VTex *out, int reset) {
    if (GN.ok != 1 || GN.prep != G.scene_frame || GN.dw != vt->w || GN.dh != vt->h || GN.fmt != vt->fmt) return 0;      /* (a new window size: the images follow at the next scene) */
    int hud = fg_hud_on() && G.hud.vt && G.hud.vt->fmt == vt->fmt;
    fg_copy(vt, GN.frame.vt);                      /* the window texture has no UNORM view of its own */
    vt_layout(GN.frame.vt, VK_IMAGE_LAYOUT_GENERAL); vt_layout(out, VK_IMAGE_LAYOUT_GENERAL);
    if (hud) vt_layout(G.hud.vt, VK_IMAGE_LAYOUT_GENERAL);
    VkImageView present = GN.frame.lvl[0], cur = hud ? (G.ufmt ? G.hud_u : G.hud.lvl[0]) : present, outv = G.ufmt ? G.out_u : G.out.lvl[0];
    fgn_flow(cur, reset);
    fgn_interpolate(present, cur, outv, hud, reset);
    {   /* this frame's source is the next one's previous (AMD's copy job) */
        VkImageCopy c; memset(&c, 0, sizeof c);
        c.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.srcSubresource.layerCount = 1; c.dstSubresource = c.srcSubresource;
        c.extent.width = (uint32_t)GN.dw; c.extent.height = (uint32_t)GN.dh; c.extent.depth = 1;
        vkCmdCopyImage(R.cmd, hud ? G.hud.vt->img : GN.frame.vt->img, VK_IMAGE_LAYOUT_GENERAL, GN.prev.vt->img, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
        fsr_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
    }
    return 1;
}
static void fga_shutdown(void) {                   /* fg_shutdown, the GPU idle: the images go with the others */
    for (int p = 0; p < N_N; p++) {
        if (GN.pipe[p]) vkDestroyPipeline(V.device, GN.pipe[p], NULL);
        if (GN.pl[p]) vkDestroyPipelineLayout(V.device, GN.pl[p], NULL);
        if (GN.dl[p]) vkDestroyDescriptorSetLayout(V.device, GN.dl[p], NULL);
    }
    if (GN.cnt) { vkDestroyBuffer(V.device, GN.cnt, NULL); vmem_free(GN.cnt_mem); }
    memset(&GN, 0, sizeof GN);
}
