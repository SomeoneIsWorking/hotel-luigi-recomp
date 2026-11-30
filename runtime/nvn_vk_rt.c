/* [hotelluigi] HL_RAY_TRACING=1 (EXPERIMENTAL, off by default, no graphics.ini key yet): hardware ray-traced ambient occlusion
 * and shadows.
 * Included at the end of nvn_vk.c. Needs VK_KHR_acceleration_structure, VK_KHR_ray_query and VK_EXT_transform_feedback.
 *
 * LM3 draws a frame as: shadow maps; a pre-pass (depth D24S8 + R32UI + RGBA8UI, about 80 draws); the lights into two
 * R11G11B10F images; its own ambient occlusion at half size (R32F depth, R8 occlusion, blurred down and up); then the
 * material pass, where every draw samples the two light images and that R8 occlusion at unit 2.
 *
 *  geometry: the game places and skins its vertices in its vertex stages, so the host has no triangles. Each pre-pass draw
 *            is noted (rt_record / rt_commit, as the motion vectors' velocity pass notes its draws) and drawn once more with
 *            the game's own vertex stage, translated again with one more output: the position in view space (inverse
 *            projection x gl_Position), caught by transform feedback into one buffer of plain triangles, rasteriser off.
 *  structure: one bottom-level structure over that buffer and a top level with one instance, both built again every frame.
 *  trace:    at the first material draw that samples the game's occlusion image, at that image's size: a ray from the eye
 *            finds the pixel's triangle (its face normal and exact place; where it does not agree with the depth buffer the
 *            visible surface is not in the structure, and the game's own value stays), then `rays` cosine-weighted rays of
 *            `radius`. A depth-aware 5 x 5 blur, and the result is blitted over the game's image: the game's own materials
 *            apply it, to the ambient light only, as they do their own.
 *
 *  shadows:  a shadowed light is one draw of the light pass whose fragment stage looks a shadow map up. Such a stage is translated
 *            again (Stage.rtsh, rt_shadow_text): each lookup's answer is replaced by a mask read at texture unit 31. Before each of
 *            its draws the light's shadow is traced into that mask at the scene's size (rt_light): rays from each pixel in the
 *            light's cone to the light. Where the light is comes from the shadow map's own pass, whose c3 is the light's
 *            view-projection. A light without one that is known (or an orthographic one) reads a 1 x 1 image of 2.0 and keeps
 *            its shadow map.
 *
 *  casters:  what a shadow can come from is what the game's own shadow maps hold: every shadow map's draws are noted like the
 *            pre-pass's and captured in world space (inverse of the draw's c3) into that map's own triangles and bottom level,
 *            placed in the top level by the camera's view matrix. So a caster outside the picture counts. A map's still part,
 *            which the game draws once and then copies, keeps its structure. The shadows' rays see these and the pre-pass
 *            (ray mask 0xff); the occlusion's rays see the pre-pass only (mask 1).
 *  cost:     a light's mask is traced only in the light's part of the picture (its frustum's corners), only where the surface
 *            faces the light, 2 rays a pixel; the light's stage reads it through a 3 x 3 tent, which takes the rays' dither
 *            out of the soft edge. All bottom levels of a frame are built in one call. Measured on an RX 9070 XT at 1080p,
 *            laundry room: casters 0.4 ms, structures 1.8 ms, 7 lights 2.1 ms, occlusion 2.1 ms.
 *
 * shortcut: the pre-pass's triangles and every shadow map that was drawn are built again each frame: the main lobby (627 000
 *   triangles) pays 4.9 ms for it. What does not move could keep its structure.
 * shortcut: casters are captured only while the shadows are on: after F6 turned them on, a map's still part that was drawn
 *   before is missing until the game draws it again (the pre-pass's triangles cover what is in the picture).
 * shortcut: triangle lists only, no tessellated or geometry-stage draws, no vertex stage that samples a texture or reads a
 *   storage buffer, alpha-tested triangles are solid; upgrade when a scene shows the gap (the log line counts what was left out).
 * shortcut: capture pipelines are made on the render thread, RT_PIPES_A_FRAME a frame (a first visit fills in over a few
 *   frames); move to a thread as fsr_mv_thread if the hitch shows.
 * shortcut: everything is built again each frame; static meshes could keep a structure of their own.
 * While the game runs, F6 steps through occlusion + shadows, occlusion only, shadows only, off (rt_mode).
 * TEST switches: HL_RT_AO=0, HL_RT_SHADOWS=0 (what F6 starts from), HL_RT_ALT=<n> (off in every second run of n frames), HL_RT_SHADOW_RAYS (2), HL_RT_SHADOW_SOFT (the light's radius, 0.03),
 *   HL_RT_RAYS (8), HL_RT_RADIUS (view units), HL_RT_POWER, HL_RT_DEBUG (1: no fallback to the game's value,
 *   2: the game's own (occlusion and shadows) left of the middle, 3: off but still captured and built, 4: writes how well the two normals agree, 5: face normals only), HL_RT_DUMP=<run>: that run's images to HL_SHOT_DIR. */

#define RT_PIPES_A_FRAME 4
#define RT_INST 65                                 /* the top level's instances: the pre-pass and 64 shadow maps' casters */
static VkPhysicalDeviceAccelerationStructureFeaturesKHR g_rt_as;
static VkPhysicalDeviceRayQueryFeaturesKHR g_rt_rq;
static VkPhysicalDeviceTransformFeedbackFeaturesEXT g_rt_xfb;
static PFN_vkCmdBindTransformFeedbackBuffersEXT rt_BindXfb;
static PFN_vkCmdBeginTransformFeedbackEXT rt_BeginXfb;
static PFN_vkCmdEndTransformFeedbackEXT rt_EndXfb;
static PFN_vkCreateAccelerationStructureKHR rt_CreateAs;
static PFN_vkDestroyAccelerationStructureKHR rt_DestroyAs;
static PFN_vkGetAccelerationStructureBuildSizesKHR rt_AsSizes;
static PFN_vkCmdBuildAccelerationStructuresKHR rt_BuildAs;
static PFN_vkGetAccelerationStructureDeviceAddressKHR rt_AsAddr;
static PFN_vkGetBufferDeviceAddress rt_BufAddr;
static PFN_vkCmdDispatchBase rt_DispatchBase;

typedef struct { VkBuffer buf; VkDeviceMemory mem; void *map; uint64_t size, addr; } RtBuf;
typedef struct { uint32_t id; int state; VkPipeline p; } RtPipe;      /* state: 0 free, 1 made, -1 this stage cannot be captured */
static RtPipe g_rtp[4096];                         /* shortcut: never emptied, as g_mvp */
enum { RT_A, RT_B, RT_N };                         /* traced (occlusion, view distance); blurred */
typedef struct { RtBuf vb, as_buf; VkAccelerationStructureKHR as; uint64_t as_addr, scratch; uint32_t room, tris; } RtGeo;      /* triangles (4 floats a vertex) and their bottom level */
struct RtLight;
typedef struct { MvDraw d; float m[16]; struct RtLight *l; } RtDraw;      /* a noted draw; a caster's: m its world from its light's clip space (column major), l its shadow map */
typedef struct { RtDraw *d; int n, cap; uint32_t verts; } RtList;
/* a shadow map: the view-projection it was drawn with (the game's c3 of that pass: row vectors), the map it is a copy of, and
 * its casters: what its own draws drew, in world space. drawn / alive: the frame it was last drawn in / last drawn, copied from or looked up by a light */
typedef struct RtLight { Tex *t, *src; float vp[16]; RtGeo geo; uint32_t verts, pend; int dirty, skip; LONG64 drawn, alive; } RtLight;
static RtLight g_rtl[64];                          /* shortcut: by the texture's address, never emptied (64 shadow maps a session); a texture made again at the same address keeps the old camera and casters until its shadow pass runs */
static struct {
    int ext, ok;                                   /* ext: the device was made with the extensions; ok: 0 not set up, 1 ready, -1 cannot run */
    RtList main, cast; LONG64 cast_frame; int open; LONG64 frame;      /* the pre-pass draws of this frame; the draws of the shadow map being drawn; open: the kind of the draw between rt_record and rt_commit */
    RtGeo geo; int casters; uint32_t cast_tris;    /* the pre-pass's triangles (view space); the casters in the top level */
    Tex *depth, *gbuf, *ao; LONG64 ao_frame, ran;         /* the pre-pass's depth; the game's occlusion image and the frame it was drawn in */
    uint32_t pipes_frame;
    RtBuf tlas_buf, scratch, inst; uint64_t tlas_scratch;
    VkAccelerationStructureKHR tlas;
    VkPipelineLayout cap_pl, pl; VkDescriptorSetLayout cap_dl, dl; VkPipeline pipe[3]; VkSampler smp, lin;
    FImg img[RT_N]; int w, h;
    FImg mask, none; int mw, mh;                   /* a light's shadow at the scene's size; 1 x 1 of 2.0 = "keep the shadow map's answer" */
    LONG64 built; uint32_t built_verts; int lights, lights_frame, marked, nolight; LONG64 tried; GameCam cam;      /* built: the frame whose structure stands; cam: its camera */
    LONG64 runs, left_out, stale, over; int pipes, bad;
} H;

static float rt_env(const char *name, float def) { const char *e = getenv(name); return e && e[0] ? (float)atof(e) : def; }
static int rt_on(void) { return H.ext && H.ok >= 0; }
/* What runs now: bit 0 the occlusion, bit 1 the shadows. Starts from HL_RT_AO / HL_RT_SHADOWS (both on); the F6 key steps
 * through both, occlusion only, shadows only, off, while the game runs (rt_present; the window's title says which).
 * TEST: HL_RT_ALT=<n>: off in every second run of n frames, so one run's pictures hold both.
 * Off is the game's own picture, but not a game that never had it on: a light stage translated for the mask stays, and reads
 * "keep the shadow map's answer" (H.none). */
extern const char *display_title_note;             /* display.c */
extern volatile LONG pcmenu_rt_key;                /* pcmenu.c pcmenu_gate: F6 presses, read on the pad's thread */
static int g_rt_mode = -1, g_rt_alt;
static int rt_mode(void) {
    if (g_rt_mode < 0) { g_rt_mode = (rt_env("HL_RT_AO", 1.0f) != 0.0f) | (rt_env("HL_RT_SHADOWS", 1.0f) != 0.0f) << 1; g_rt_alt = (int)rt_env("HL_RT_ALT", 0.0f); }
    return g_rt_alt > 0 && (F.frame / g_rt_alt) % 2 ? 0 : g_rt_mode;
}
static void rt_off(const char *why) { printf("nvn_vk_rt: ray tracing is off: %s\n", why); fflush(stdout); H.ok = -1; }

/* nvn_vk_draw.c vkd_device_info, before the features are read: asked for only with HL_RAY_TRACING=1 (nobody else's device changes) */
static void **rt_device_exts(const VkExtensionProperties *dext, uint32_t ndext, void **tail) {
    static const char *const k[4] = {"VK_KHR_deferred_host_operations", "VK_KHR_acceleration_structure", "VK_KHR_ray_query", "VK_EXT_transform_feedback"};
    const char *e = getenv("HL_RAY_TRACING");
    if (!e || !atoi(e)) return tail;
    for (int i = 0; i < 4; i++) if (!has_name(dext, ndext, k[i])) { printf("nvn_vk_rt: HL_RAY_TRACING=1, but the GPU or its driver has no %s: ray tracing is off\n", k[i]); return tail; }
    for (int i = 0; i < 4; i++) D.exts[D.next++] = k[i];
    g_rt_as.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR; *tail = &g_rt_as; tail = &g_rt_as.pNext;
    g_rt_rq.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR; *tail = &g_rt_rq; tail = &g_rt_rq.pNext;
    g_rt_xfb.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TRANSFORM_FEEDBACK_FEATURES_EXT; *tail = &g_rt_xfb; tail = &g_rt_xfb.pNext;
    H.ext = 1;
    return tail;
}

/* a buffer with memory of its own: vmem_alloc's blocks are not allocated for device addresses */
static RtBuf rt_buf(uint64_t size, VkFlags usage, int host) {
    RtBuf b; memset(&b, 0, sizeof b);
    VkBufferCreateInfo ci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = size; ci.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT; ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VKC(vkCreateBuffer(V.device, &ci, NULL, &b.buf));
    VkMemoryRequirements rq; vkGetBufferMemoryRequirements(V.device, b.buf, &rq);
    VkFlags want = host ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    uint32_t type = 0;
    while (type < D.mp.memoryTypeCount && !((rq.memoryTypeBits >> type & 1) && (D.mp.memoryTypes[type].propertyFlags & want) == want)) type++;
    if (type == D.mp.memoryTypeCount) vkd_fail("ray tracing: no memory type for a buffer of %llu MB", (unsigned long long)(size >> 20));
    VkMemoryAllocateFlagsInfo fi = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO}; fi.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.pNext = &fi; ai.allocationSize = rq.size; ai.memoryTypeIndex = type;
    VKC(vkAllocateMemory(V.device, &ai, NULL, &b.mem));
    VKC(vkBindBufferMemory(V.device, b.buf, b.mem, 0));
    if (host) VKC(vkMapMemory(V.device, b.mem, 0, VK_WHOLE_SIZE, 0, &b.map));
    VkBufferDeviceAddressInfo di = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO}; di.buffer = b.buf;
    b.addr = rt_BufAddr(V.device, &di); b.size = size;
    return b;
}
static void rt_buf_free(RtBuf *b) { if (b->buf) { vkDestroyBuffer(V.device, b->buf, NULL); vkFreeMemory(V.device, b->mem, NULL); } memset(b, 0, sizeof *b); }

static const char k_rt_head[] =
    "#version 460\n#extension GL_EXT_ray_query : require\nlayout(local_size_x = 8, local_size_y = 8) in;\n"
    "layout(set = 0, binding = 0) uniform sampler2D dep;\nlayout(set = 0, binding = 1) uniform sampler2D gao;\nlayout(set = 0, binding = 2) uniform sampler2D ta;\n"
    "layout(set = 0, binding = 3, rg16f) writeonly uniform image2D o0;\n"
    "layout(set = 0, binding = 4) uniform accelerationStructureEXT tlas;\nlayout(std430, set = 0, binding = 5) readonly buffer VB { float vb[]; };\nlayout(set = 0, binding = 6) uniform usampler2D gb;\n"
    /* pr: P00, P11, P02, P12; ab: P22, P23, frame, mode; sz: w, h, rays, 0; k: radius, power, 0, 0 */
    "layout(push_constant) uniform U { vec4 pr; vec4 ab; vec4 sz; @ } u;\n"      /* @: "vec4 k;", or the light's "vec4 lp; mat4 lm;" (rt_setup) */
    /* a triangle the game's rasteriser culled from the camera does not exist for the rays either: LM3 shows a room as a cutaway, the
     * wall between the camera and the room is drawn and only its back faces hide it. vb: 4 floats a vertex, the 4th the draw's rule. */
    "bool seen(int prim) {\n  int i = prim * 12;\n  float f = vb[i + 3];\n  if (f == 0.0) return true;\n"
    "  vec3 a = vec3(vb[i], vb[i + 1], vb[i + 2]), b = vec3(vb[i + 4], vb[i + 5], vb[i + 6]), c = vec3(vb[i + 8], vb[i + 9], vb[i + 10]);\n"
    "  return dot(cross(b - a, c - a), a) * f < 0.0;\n}\n"
    "void main() {\n  ivec2 p = ivec2(gl_GlobalInvocationID.xy);\n  if (p.x >= int(u.sz.x) || p.y >= int(u.sz.y)) return;\n"
    "  vec2 uv = (vec2(p) + 0.5) / u.sz.xy;\n";

static const char k_rt_trace[] =
    "  float d = textureLod(dep, uv, 0.0).r, g = textureLod(gao, uv, 0.0).r;\n  int mode = int(u.ab.w);\n"
    "  if (d >= 1.0 || mode == 3 || (mode == 2 && uv.x < 0.5)) { imageStore(o0, p, vec4(g, 0.0, 0.0, 0.0)); return; }\n"
    "  float L = u.ab.y / (u.ab.x + d);\n"                                                      /* view distance of a device depth (0 .. 1) */
    "  vec3 e = vec3((uv.x * 2.0 - 1.0 + u.pr.z) / u.pr.x, (1.0 - uv.y * 2.0 + u.pr.w) / u.pr.y, -1.0);\n"
    "  float el = length(e), want = L * el;\n  vec3 dir = e / el;\n"
    "  rayQueryEXT q;\n  rayQueryInitializeEXT(q, tlas, gl_RayFlagsNoneEXT, 0x01, vec3(0.0), 0.0, dir, want * 1.05 + 0.01);\n"
    "  while (rayQueryProceedEXT(q)) if (seen(rayQueryGetIntersectionPrimitiveIndexEXT(q, false))) rayQueryConfirmIntersectionEXT(q);\n"
    "  float t = rayQueryGetIntersectionTEXT(q, true);\n"
    "  if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT || abs(t - want) > 0.02 * want + 0.002) {\n"
    "    imageStore(o0, p, vec4(mode == 1 ? 1.0 : g, -L, 0.0, 0.0)); return;\n  }\n"         /* the visible surface is not in the structure: the game's own value */
    "  int i = rayQueryGetIntersectionPrimitiveIndexEXT(q, true) * 12;\n"
    "  vec3 a = vec3(vb[i], vb[i + 1], vb[i + 2]), b = vec3(vb[i + 4], vb[i + 5], vb[i + 6]), c = vec3(vb[i + 8], vb[i + 9], vb[i + 10]);\n"
    "  vec3 n = normalize(cross(b - a, c - a));\n  if (dot(n, dir) > 0.0) n = -n;\n"
    "  vec3 o = dir * t + n * (0.002 * t + 0.0005);\n"
    /* the rays' hemisphere: the game's own smooth normal (the pre-pass's R32UI: 10 and 14 bits of a view-space normal, Lambert azimuthal, as the
     * game's occlusion stage reads it); the triangle's own where the two disagree (an edge pixel) */
    "  uint gv = textureLod(gb, uv, 0.0).r;\n  vec2 en = vec2(float(gv >> 22) * (2.0 / 1023.0), float((gv >> 8) & 0x3fffu) * (2.0 / 16383.0)) - 1.0;\n"
    "  float ef = clamp(1.0 - dot(en, en), 0.0, 1.0);\n  vec3 ns = normalize(vec3(2.0 * en * sqrt(ef), 2.0 * ef - 1.0));\n"
    "  if (mode == 4) { imageStore(o0, p, vec4(dot(ns, n), L, 0.0, 0.0)); return; }\n"      /* TEST: how well the two agree */
    "  if (dot(ns, n) > 0.3 && mode != 5) n = ns;\n"
    "  vec3 tx = normalize(abs(n.y) < 0.99 ? cross(n, vec3(0.0, 1.0, 0.0)) : cross(n, vec3(1.0, 0.0, 0.0))), ty = cross(n, tx);\n"
    "  float fr = u.ab.z, r0 = fract(52.9829189 * fract(dot(vec2(p) + 5.588238 * fr, vec2(0.06711056, 0.00583715))));\n"      /* interleaved gradient noise, moved each frame: the game's TAA averages it */
    "  int N = int(u.sz.z);\n  float vis = 0.0;\n"
    "  for (int s = 0; s < N; s++) {\n"
    "    float r1 = fract(r0 + float(s) * 0.618034), r2 = (float(s) + fract(r0 * 7.0 + 0.5)) / float(N), ph = 6.2831853 * r1, sr = sqrt(r2);\n"
    "    vec3 rd = tx * cos(ph) * sr + ty * sin(ph) * sr + n * sqrt(1.0 - r2);\n"
    "    rayQueryEXT a2;\n    rayQueryInitializeEXT(a2, tlas, gl_RayFlagsTerminateOnFirstHitEXT, 0x01, o, 0.0, rd, u.k.x);\n"
    "    while (rayQueryProceedEXT(a2)) if (seen(rayQueryGetIntersectionPrimitiveIndexEXT(a2, false))) rayQueryConfirmIntersectionEXT(a2);\n"
    "    if (rayQueryGetIntersectionTypeEXT(a2, true) == gl_RayQueryCommittedIntersectionNoneEXT) vis += 1.0;\n"
    "    else { float f = rayQueryGetIntersectionTEXT(a2, true) / u.k.x; vis += f * f; }\n"      /* a far hit occludes less */
    "  }\n  imageStore(o0, p, vec4(pow(vis / float(N), u.k.y), L, 0.0, 0.0));\n}\n";

static const char k_rt_blur[] =
    "  vec2 c = texelFetch(ta, p, 0).rg;\n  if (c.g <= 0.0) { imageStore(o0, p, vec4(c.r)); return; }\n"      /* the sky, or the game's own value: as it is */
    "  float s = 0.0, ws = 0.0;\n"
    "  for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) {\n"
    "    vec2 q = texelFetch(ta, clamp(p + ivec2(x, y), ivec2(0), ivec2(u.sz.xy) - 1), 0).rg;\n"
    "    float w = q.g > 0.0 ? exp(-abs(q.g - c.g) / (0.02 * c.g)) * exp(-float(x * x + y * y) / 4.5) : 0.0;\n"
    "    s += q.r * w; ws += w;\n  }\n  imageStore(o0, p, vec4(s / ws));\n}\n";

/* a light's shadow, at the scene's size, before that light's draw: 1 lit, 0 in shadow (2 = "keep the shadow map's answer").
 * lp: the light's place in view space, w: the reach around it that casts nothing (its shadow map's near plane: the lamp's own
 * shade, the torch in Luigi's hand); lm: the light's clip space from view space; sz: w, h, rays, the light's radius. */
static const char k_rt_shadow[] =
    "  float d = textureLod(dep, uv, 0.0).r;\n  int mode = int(u.ab.w);\n"
    "  if (mode == 2 && uv.x < 0.5) { imageStore(o0, p, vec4(2.0)); return; }\n"               /* TEST: the game's own shadow left of the middle */
    "  if (d >= 1.0) { imageStore(o0, p, vec4(1.0)); return; }\n"
    "  float L = u.ab.y / (u.ab.x + d);\n"
    "  vec3 P = vec3((uv.x * 2.0 - 1.0 + u.pr.z) / u.pr.x, (1.0 - uv.y * 2.0 + u.pr.w) / u.pr.y, -1.0) * L;\n"
    "  vec4 c = u.lm * vec4(P, 1.0);\n"
    "  if (c.w <= 0.0 || abs(c.x) > c.w || abs(c.y) > c.w || c.z > c.w) { imageStore(o0, p, vec4(1.0)); return; }\n"      /* outside the light's cone or past its reach: its stage gives no light there */
    "  uint gv = textureLod(gb, uv, 0.0).r;\n  vec2 en = vec2(float(gv >> 22) * (2.0 / 1023.0), float((gv >> 8) & 0x3fffu) * (2.0 / 16383.0)) - 1.0;\n"
    "  float ef = clamp(1.0 - dot(en, en), 0.0, 1.0);\n  vec3 n = normalize(vec3(2.0 * en * sqrt(ef), 2.0 * ef - 1.0));\n"
    "  vec3 o = P + n * (0.004 * L + 0.003), ld = normalize(u.lp.xyz - o);\n"
    "  if (dot(n, ld) <= 0.0) { imageStore(o0, p, vec4(0.0)); return; }\n"                     /* it faces away: its own body is in the way */
    "  vec3 tx = normalize(abs(ld.y) < 0.99 ? cross(ld, vec3(0.0, 1.0, 0.0)) : cross(ld, vec3(1.0, 0.0, 0.0))), ty = cross(ld, tx);\n"
    "  float fr = u.ab.z, r0 = fract(52.9829189 * fract(dot(vec2(p) + 5.588238 * fr, vec2(0.06711056, 0.00583715))));\n"
    "  int N = int(u.sz.z);\n  float vis = 0.0;\n"
    "  for (int s = 0; s < N; s++) {\n"
    "    float a = 6.2831853 * fract(r0 + float(s) * 0.618034), rr = u.sz.w * sqrt((float(s) + fract(r0 * 7.0 + 0.5)) / float(N));\n"
    "    vec3 t2 = u.lp.xyz + (tx * cos(a) + ty * sin(a)) * rr - o;\n    float d2 = length(t2), tm = d2 - u.lp.w;\n"
    "    if (tm <= 0.0) { vis += 1.0; continue; }\n"
    "    rayQueryEXT q;\n    rayQueryInitializeEXT(q, tlas, gl_RayFlagsTerminateOnFirstHitEXT, 0xff, o, 0.0, t2 / d2, tm);\n"
    "    while (rayQueryProceedEXT(q)) if (seen(rayQueryGetIntersectionPrimitiveIndexEXT(q, false))) rayQueryConfirmIntersectionEXT(q);\n"
    "    if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT) vis += 1.0;\n"
    "    if (s == 1 && N > 2 && (vis == 0.0 || vis == 2.0)) { vis *= 0.5 * float(N); break; }\n"      /* the first two agree: not a shadow's edge, the rest would say the same */
    "  }\n  imageStore(o0, p, vec4(vis / float(N)));\n}\n";

/* nvn_vk_m4.c, the translation of a light's fragment stage (Stage.rtsh): every shadow-map lookup goes through rt_sh(), which
 * answers with the ray-traced mask at unit 31 where that has an answer. The stage's own lookups stay, as the fallback. */
static void rt_shadow_text(MxOut *out, unsigned tex_base) {
    char *m = strstr(out->glsl, "void main() {\n");
    if (!m || out->nsmp >= 64 || (out->tex_units >> 31 & 1)) return;
    FsrStr s = {0};
    char decl[1024];
    snprintf(decl, sizeof decl, "layout(set = 1, binding = %u) uniform sampler2D rt_mask;\n"
             /* four taps between the pixels with a linear sampler: a 3 x 3 tent, which takes the rays' dither out of a shadow's soft edge */
             "float rt_m() { vec2 s = 1.0 / vec2(textureSize(rt_mask, 0)), c = gl_FragCoord.xy * s, h = 0.5 * s;\n"
             "  return 0.25 * (textureLod(rt_mask, c + vec2(-h.x, -h.y), 0.0).r + textureLod(rt_mask, c + vec2(h.x, -h.y), 0.0).r + textureLod(rt_mask, c + vec2(-h.x, h.y), 0.0).r + textureLod(rt_mask, c + h, 0.0).r); }\n"
             "float rt_sh(float s) { float m = rt_m(); return m > 1.5 ? s : m; }\nvec4 rt_sh(vec4 s) { float m = rt_m(); return m > 1.5 ? s : vec4(m); }\n", tex_base + 31);
    fsr_put(&s, out->glsl, (size_t)(m - out->glsl)); fsr_put(&s, decl, strlen(decl));
    for (const char *l = m; *l; ) {
        const char *e = strchr(l, '\n'); e = e ? e + 1 : l + strlen(l);
        const char *q = l;
        while (q < e) {
            const char *close = NULL;
            if (!strncmp(q, "texture", 7) && (q == l || (!isalnum((unsigned char)q[-1]) && q[-1] != '_'))) {      /* a texture call: to its closing bracket */
                const char *b = q; int depth = 0;
                while (b < e && *b != '(') b++;
                for (; b < e; b++) { if (*b == '(') depth++; else if (*b == ')' && !--depth) { close = b + 1; break; } }
                if (close && !memmem(q, (size_t)(close - q), "Shadow", 6)) close = NULL;
            }
            if (close) { fsr_put(&s, "rt_sh(", 6); fsr_put(&s, q, (size_t)(close - q)); fsr_put(&s, ")", 1); q = close; }
            else { fsr_put(&s, q, 1); q++; }
        }
        l = e;
    }
    free(out->glsl); out->glsl = s.p;
    out->smp[out->nsmp].unit = 31; out->smp[out->nsmp].shadow = 0; out->smp[out->nsmp].binding = (uint16_t)(tex_base + 31); snprintf(out->smp[out->nsmp].type, sizeof out->smp[0].type, "sampler2D");
    out->nsmp++;
}

static int rt_setup(void) {                        /* render thread, once */
    if (D.use_rp || !D.has_vids || !D.has_push) { rt_off("it needs dynamic rendering, VK_EXT_vertex_input_dynamic_state and VK_KHR_push_descriptor"); return 0; }
    if (!g_rt_as.accelerationStructure || !g_rt_rq.rayQuery || !g_rt_xfb.transformFeedback || !D.f12.bufferDeviceAddress) { rt_off("the device has the extensions but not the features (acceleration structure, ray query, transform feedback, buffer device address)"); return 0; }
    if (!fmt_supported(VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT | VK_FORMAT_FEATURE_BLIT_SRC_BIT)) { rt_off("no RG16F storage images"); return 0; }
#define RTF(v, name) v = (void *)vkGetDeviceProcAddr(V.device, name); if (!v) { rt_off("the driver does not export " name); return 0; }
    RTF(rt_BindXfb, "vkCmdBindTransformFeedbackBuffersEXT") RTF(rt_BeginXfb, "vkCmdBeginTransformFeedbackEXT") RTF(rt_EndXfb, "vkCmdEndTransformFeedbackEXT")
    RTF(rt_CreateAs, "vkCreateAccelerationStructureKHR") RTF(rt_DestroyAs, "vkDestroyAccelerationStructureKHR") RTF(rt_AsSizes, "vkGetAccelerationStructureBuildSizesKHR")
    RTF(rt_BuildAs, "vkCmdBuildAccelerationStructuresKHR") RTF(rt_AsAddr, "vkGetAccelerationStructureDeviceAddressKHR") RTF(rt_BufAddr, "vkGetBufferDeviceAddress") RTF(rt_DispatchBase, "vkCmdDispatchBase")
#undef RTF
    {   /* the capture: the vertex stage's constant buffers 1 .. 17 and the inverse projection at 60 */
        VkDescriptorSetLayoutBinding lb[18];
        for (uint32_t n = 0; n < 18; n++) { VkDescriptorSetLayoutBinding b = {n < 17 ? n + 1 : 60u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, NULL}; lb[n] = b; }
        VkDescriptorSetLayoutCreateInfo li = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR; li.bindingCount = 18; li.pBindings = lb;
        VKC(vkCreateDescriptorSetLayout(V.device, &li, NULL, &H.cap_dl));
        VkPushConstantRange pr = {VK_SHADER_STAGE_VERTEX_BIT, 0, 16};
        VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1; pli.pSetLayouts = &H.cap_dl; pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr;
        VKC(vkCreatePipelineLayout(V.device, &pli, NULL, &H.cap_pl));
    }
    {   static const VkDescriptorType ty[7] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                                               VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER};
        VkDescriptorSetLayoutBinding lb[7];
        for (uint32_t i = 0; i < 7; i++) { VkDescriptorSetLayoutBinding b = {i, ty[i], 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL}; lb[i] = b; }
        VkDescriptorSetLayoutCreateInfo li = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR; li.bindingCount = 7; li.pBindings = lb;
        VKC(vkCreateDescriptorSetLayout(V.device, &li, NULL, &H.dl));
        VkPushConstantRange pc = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 128};
        VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1; pli.pSetLayouts = &H.dl; pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pc;
        VKC(vkCreatePipelineLayout(V.device, &pli, NULL, &H.pl));
    }
    for (int p = 0; p < 3; p++) {
        static const char *const body[3] = {k_rt_trace, k_rt_blur, k_rt_shadow}, *const what[3] = {"ray tracing, trace", "ray tracing, blur", "ray tracing, a light's shadow"};
        FsrStr src = {0};
        const char *at = strchr(k_rt_head, '@'), *mem = p == 2 ? "vec4 lp; mat4 lm;" : "vec4 k;";
        fsr_put(&src, k_rt_head, (size_t)(at - k_rt_head)); fsr_put(&src, mem, strlen(mem)); fsr_put(&src, at + 1, strlen(at + 1));
        fsr_put(&src, body[p], strlen(body[p]));
        VkShaderModule mod = module_from_glsl(5, src.p, what[p], &g_spv_unused);
        free(src.p);
        if (!mod) { rt_off("a pass did not compile (the line before names it)"); return 0; }
        VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; ci.stage.module = mod; ci.stage.pName = "main"; ci.layout = H.pl;
        if (p == 2) ci.flags = VK_PIPELINE_CREATE_DISPATCH_BASE_BIT;      /* a light's shadow covers the light's part of the picture only */
        VkResult r = vkCreateComputePipelines(V.device, g_pcache, 1, &ci, NULL, &H.pipe[p]);
        vkDestroyShaderModule(V.device, mod, NULL);
        if (r != VK_SUCCESS) { rt_off("vkCreateComputePipelines failed"); return 0; }
    }
    VkSamplerCreateInfo si = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_NEAREST; si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VKC(vkCreateSampler(V.device, &si, NULL, &H.smp));
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    VKC(vkCreateSampler(V.device, &si, NULL, &H.lin));
    H.geo.vb = rt_buf(96ull << 20, VK_BUFFER_USAGE_TRANSFORM_FEEDBACK_BUFFER_BIT_EXT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 0);      /* shortcut: 2 million triangles a frame, more are left out (counted) */
    H.inst = rt_buf(4 * RT_INST * sizeof(VkAccelerationStructureInstanceKHR), VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, 1);
    H.ok = 1;
    printf("nvn_vk_rt: HL_RAY_TRACING=1: hardware ray-traced ambient occlusion (experimental) is set up\n");
    return 1;
}

/* the capture pipeline of a vertex stage (render thread): the game's stage with its view-space position as one more output,
 * caught by transform feedback. NULL: none, or not this frame. */
static VkPipeline rt_pipe(VStage *vs, int now) {      /* now: a caster's: its shadow map may be drawn only once, so no waiting for a later frame */
    RtPipe *rp = NULL;
    for (unsigned i = vs->id & 4095, n = 0; n < 4096; i = (i + 1) & 4095, n++) {
        if (g_rtp[i].state && g_rtp[i].id == vs->id) return g_rtp[i].p;
        if (!g_rtp[i].state) { rp = &g_rtp[i]; break; }
    }
    SSrc src;
    if (!rp || (!now && H.pipes_frame >= RT_PIPES_A_FRAME)) return NULL;
    H.pipes_frame++;
    rp->id = vs->id; rp->state = -1; H.bad++;
    if (vs->nsmp || vs->ssbos || vs->images || !ssrc_of(&src, R.prog[0], 0)) return NULL;
    MxIn in; MxOut out;
    memset(&in, 0, sizeof in); memset(&out, 0, sizeof out);
    in.stage = 0; in.code = src.code; in.code_len = src.code_len; in.cdata = src.cdata; in.cdata_size = src.cdata ? src.cdata_size : 0;
    in.int_attrs = vs->key[0]; in.sint_attrs = vs->key[1]; in.int_tex = vs->key[2]; in.sint_tex = vs->key[3];
    in.target = 1; in.ssbo_base = 20; in.image_base = 32; in.wmask_binding = 38; in.loopdebug = vk_loopdebug();      /* as fsr_mv_build */
    if (!mx_translate(&in, &out)) return NULL;
    int loc = 0;
    while (loc < 32 && (out.out_attr >> loc & 1)) loc++;
    char *m = strstr(out.glsl, "void main() {\n");
    VkShaderModule vm = NULL;
    if (m && loc < 32 && !out.nsmp && !out.ssbos && !out.images) {
        FsrStr s = {0};
        char tail[600];
        fsr_put(&s, out.glsl, (size_t)(m - out.glsl)); fsr_put(&s, "void mx_body() {\n", 17); fsr_put(&s, m + 14, strlen(m + 14));
        snprintf(tail, sizeof tail, "layout(std430, set = 0, binding = 60) readonly buffer RTU { mat4 rt_ip; float rt_cull; };\n"
                 "layout(location = %d, xfb_buffer = 0, xfb_offset = 0, xfb_stride = 16) out vec4 rt_pos;\n"
                 "void main() {\n mx_body();\n vec4 v = rt_ip * gl_Position;\n rt_pos = vec4(v.xyz / v.w, rt_cull);\n"
                 " if (!(dot(rt_pos.xyz, rt_pos.xyz) < 1e12)) rt_pos.xyz = vec3(uintBitsToFloat(0x7fc00000u));\n}\n", loc);      /* not finite: NaN, a triangle the structure leaves out */
        fsr_put(&s, tail, strlen(tail));
        vm = module_from_glsl(0, s.p, "ray tracing, a vertex stage", &g_spv_unused);
        free(s.p);
    }
    free(out.glsl);
    if (!vm) return NULL;
    VkPipelineShaderStageCreateInfo st = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    st.stage = VK_SHADER_STAGE_VERTEX_BIT; st.module = vm; st.pName = "main";
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.rasterizerDiscardEnable = VK_TRUE; rs.polygonMode = VK_POLYGON_MODE_FILL; rs.lineWidth = 1.0f;
    VkDynamicState dyn[1] = {VK_DYNAMIC_STATE_VERTEX_INPUT_EXT};
    VkPipelineDynamicStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    ds.dynamicStateCount = 1; ds.pDynamicStates = dyn;
    VkPipelineRenderingCreateInfo ren = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    VkGraphicsPipelineCreateInfo gi = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gi.pNext = &ren; gi.stageCount = 1; gi.pStages = &st; gi.pInputAssemblyState = &ia; gi.pRasterizationState = &rs; gi.pDynamicState = &ds; gi.layout = H.cap_pl;
    VkResult r = vkCreateGraphicsPipelines(V.device, g_pcache, 1, &gi, NULL, &rp->p);
    vkDestroyShaderModule(V.device, vm, NULL);
    if (r != VK_SUCCESS) { rp->p = NULL; return NULL; }
    rp->state = 1; H.bad--; H.pipes++;
    return rp->p;
}

static RtLight *rt_light_of(Tex *t, int make) {
    int i;
    for (i = 0; i < 64 && g_rtl[i].t; i++) if (g_rtl[i].t == t) return &g_rtl[i];
    if (!make || i == 64) return NULL;
    g_rtl[i].t = t;
    return &g_rtl[i];
}
/* nvn_vk_draw.c draw_prepare: 1 a draw of the pre-pass (depth + R32UI + RGBA8UI, depth written, a fragment stage);
 * 2 a shadow map's draw (D16 alone, depth written), while the shadows are on: a caster; 0 neither */
static int rt_wants(VStage *fs, int other_stages) {
    H.open = 0;                                    /* (a draw prepared twice, or one not noted: nothing to commit) */
    if (!rt_on() || !rt_mode() || !R.depth.tex || R.depth.tex->dead || !((R.ds >> 1) & 1)) return 0;
    int kind = R.ncol == 2 && fs && R.col[0].tex && R.col[0].tex->b.format == 0xb && R.depth.tex->b.width >= 640 ? 1 :
               !R.ncol && R.depth.tex->b.format == 0x32 && (rt_mode() & 2) && R.ubo[0][0].addr && R.ubo[0][0].size >= 64 ? 2 : 0;
    if (kind && other_stages) { H.left_out++; return 0; }
    return kind;
}
/* draw_prepare, after the game's vertex buffers are bound (as fsr_mv_record): the draw's state as the command buffer has it now */
static void rt_record(int kind, VStage *vs, const BufRef *bufs, uint32_t vnb, const VkVertexInputBindingDescription2EXT *vbd, uint32_t vna, const VkVertexInputAttributeDescription2EXT *vad,
                      const VkBuffer *vb, const VkDeviceSize *vo, VRes **vkept, int from_cb) {
    if (H.ok == 0 && !rt_setup()) return;
    RtList *ls = kind == 1 ? &H.main : &H.cast;
    if (kind == 1) {
        if (H.frame != F.frame) { H.frame = F.frame; ls->n = 0; ls->verts = 0; H.pipes_frame = 0; H.depth = R.depth.tex; H.gbuf = R.col[0].tex; }
        if (H.depth != R.depth.tex) return;        /* (shortcut, as the velocity pass: the first depth image of the frame is the scene's) */
    } else {
        RtLight *l = rt_light_of(R.depth.tex, 1);
        if (!l) { H.left_out++; return; }
        H.cast_frame = F.frame;                    /* (rt_draw captured an earlier frame's before this one's first) */
    }
    if (from_cb || vnb > 17 || vna > 16 || g_dsh_topo != (int)VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST) { H.left_out++; return; }
    VkPipeline p = rt_pipe(vs, kind == 2);
    if (!p) { H.left_out++; return; }
    if (ls->n == ls->cap) { ls->cap = ls->cap ? ls->cap * 2 : 256; ls->d = realloc(ls->d, (size_t)ls->cap * sizeof *ls->d); }
    RtDraw *rd = &ls->d[ls->n];
    MvDraw *e = &rd->d;
    e->gen = (uint32_t)R.ring_gen; e->p = p; e->nb = 0;
    for (unsigned n = 1, ib = 0; n < 18; n++) {    /* the vertex stage's buffers lead draw_prepare's list, in this order */
        if (!(vs->cbufs >> n & 1)) continue;
        const BufRef *b = &bufs[ib++];
        if (!b->zero && b->buf != R.ring) { H.left_out++; return; }
        e->b[e->nb].binding = n; e->b[e->nb].buf = b->zero ? R.zero : b->buf; e->b[e->nb].off = b->zero ? 0 : b->off; e->b[e->nb].range = b->zero ? 65536 : b->size; e->nb++;
    }
    e->vnb = vnb; e->vna = vna;
    memcpy(e->vbd, vbd, vnb * sizeof *vbd); memcpy(e->vad, vad, vna * sizeof *vad); memcpy(e->vb, vb, vnb * sizeof *vb); memcpy(e->vo, vo, vnb * sizeof *vo);
    for (int i = 0; i < 16; i++) if (vkept[i] && vkept[i]->busy < R.serial + 256) vkept[i]->busy = R.serial + 256;      /* a kept buffer dropped before the capture stays until it has run */
    e->cull = g_dsh.cull; e->ff = g_dsh.ff;
    e->pc[0] = (uint32_t)R.alpha_func; memcpy(&e->pc[1], &R.alpha_ref, 4); memcpy(&e->pc[2], &R.point_size, 4);
    if (kind == 2) {                               /* a caster: the world from the light's clip space, the inverse of this draw's own c3 */
        rd->l = rt_light_of(R.depth.tex, 0);
        const float *q = (const float *)P(R.ubo[0][0].addr);
        double lvp[16], inv[16];
        for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) lvp[r * 4 + c] = q[c * 4 + r];
        fsr_inv4(lvp, inv);
        for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) rd->m[c * 4 + r] = (float)inv[r * 4 + c];
    }
    H.open = kind;
}
/* after the game's own draw call: the draw's numbers */
static void rt_commit(int indexed, VkBuffer ib, VkDeviceSize iboff, VkIndexType it, uint32_t count, uint32_t inst, uint32_t first, int32_t base, uint32_t first_inst, VRes *ikept) {
    if (!H.open) return;
    RtList *ls = H.open == 1 ? &H.main : &H.cast;
    H.open = 0;
    if (!inst) inst = 1;
    count -= count % 3;
    uint64_t nv = (uint64_t)count * inst;
    if (!count || (indexed && ib != R.ring && !ikept)) { H.left_out++; return; }
    if (((uint64_t)ls->verts + nv) * 16 > (ls == &H.main ? H.geo.vb.size : 256ull << 20)) { H.over++; return; }
    if (ikept && ikept->busy < R.serial + 256) ikept->busy = R.serial + 256;
    MvDraw *e = &ls->d[ls->n++].d;
    e->indexed = indexed; e->ib = ib; e->iboff = iboff; e->it = it; e->count = count; e->inst = inst; e->first = first; e->base = base; e->first_inst = first_inst;
    ls->verts += (uint32_t)nv;
}

/* A list's draws once more, into `dst` from vertex `at` on; returns the vertices written.
 * ip: the pre-pass's draws (the inverse projection: view space, with each draw's culling rule); NULL: casters, each with its own
 * matrix (world space, no rule). A draw whose bytes went with a ring wrap: the pre-pass gives up the frame (0: last frame's
 * structure stays), a caster is left out. */
static uint32_t rt_capture(RtList *ls, VkBuffer dst, uint32_t at, const float *ip) {
    uint32_t at0 = at;
    uint64_t ip_off[3], *off = ip ? NULL : malloc((size_t)ls->n * sizeof *off);
    if (ip) { for (int i = 0; i < 3; i++) { float u[20]; memcpy(u, ip, 64); u[16] = (float)(i - 1); ip_off[i] = ring_raw(u, sizeof u); } }
    else for (int i = 0; i < ls->n; i++) { float u[20]; memcpy(u, ls->d[i].m, 64); u[16] = 0.0f; off[i] = ring_raw(u, sizeof u); }
    if (ip) for (int i = 0; i < ls->n; i++) if (ls->d[i].d.gen != (uint32_t)R.ring_gen) { H.stale++; cmd_begin(); return 0; }      /* (after the uploads: they may wrap the ring) */
    cmd_begin();                                   /* (an upload that wrapped the ring gave the command buffer to the GPU) */
    VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea.extent.width = ri.renderArea.extent.height = 1; ri.layerCount = 1;
    vkCmdBeginRendering(R.cmd, &ri);
    VkPipeline bound = NULL;
    for (int i = 0; i < ls->n; i++) {
        const MvDraw *e = &ls->d[i].d;
        VkWriteDescriptorSet wr[20]; VkDescriptorBufferInfo bi[20];
        int k;
        RtLight *l = ip ? NULL : ls->d[i].l;
        if (e->gen != (uint32_t)R.ring_gen) { H.left_out++; continue; }
        if (l) { if (l->skip) continue; dst = l->geo.vb.buf; at = l->verts; l->verts += e->count * e->inst; }
        for (k = 0; k < e->nb; k++) {
            bi[k].buffer = e->b[k].buf; bi[k].offset = e->b[k].off; bi[k].range = e->b[k].range;
            wr[k] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, NULL, e->b[k].binding, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, NULL, &bi[k], NULL};
        }
        int f = e->cull == VK_CULL_MODE_BACK_BIT ? 1 : e->cull == VK_CULL_MODE_FRONT_BIT ? -1 : 0;
        if (e->ff != VK_FRONT_FACE_COUNTER_CLOCKWISE) f = -f;
        bi[k].buffer = R.ring; bi[k].offset = ip ? ip_off[f + 1] : off[i]; bi[k].range = 80;
        wr[k] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, NULL, 60, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, NULL, &bi[k], NULL}; k++;
        if (e->p != bound) { vkCmdBindPipeline(R.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, e->p); bound = e->p; }
        vkCmdSetVertexInputEXT(R.cmd, e->vnb, e->vbd, e->vna, e->vad);
        if (e->vnb) vkCmdBindVertexBuffers(R.cmd, 0, e->vnb, e->vb, e->vo);
        vkCmdPushDescriptorSetKHR(R.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, H.cap_pl, 0, (uint32_t)k, wr);
        vkCmdPushConstants(R.cmd, H.cap_pl, VK_SHADER_STAGE_VERTEX_BIT, 0, 12, e->pc);
        if (e->indexed) vkCmdBindIndexBuffer(R.cmd, e->ib, e->iboff, e->it);
        VkDeviceSize o = (VkDeviceSize)at * 16, size = (VkDeviceSize)e->count * e->inst * 16;
        rc_flush();                                /* (HL_VK_REC: the calls below are not the recorder's) */
        rt_BindXfb(R.cmd, 0, 1, &dst, &o, &size);
        rt_BeginXfb(R.cmd, 0, 0, NULL, NULL);
        if (e->indexed) vkCmdDrawIndexed(R.cmd, e->count, e->inst, e->first, e->base, e->first_inst);
        else vkCmdDraw(R.cmd, e->count, e->inst, e->first, e->first_inst);
        rc_flush();
        rt_EndXfb(R.cmd, 0, 0, NULL, NULL);
        at += e->count * e->inst;
    }
    vkCmdEndRendering(R.cmd);
    free(off);
    R.pipe_bound = NULL; dsh_forget(); R.dyn_dirty = R.vi_dirty = R.dyn3_dirty = 1;      /* a pipeline and dynamic state of our own */
    return at - at0;
}

static void rt_as_fill(VkAccelerationStructureBuildGeometryInfoKHR *b, VkAccelerationStructureGeometryKHR *g, int top) {
    memset(b, 0, sizeof *b);
    b->sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR; b->type = top ? VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR : VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    b->flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR; b->mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR; b->geometryCount = 1; b->pGeometries = g;
}
/* room for a structure of sz's size: made (again) when it is too small (the GPU waited for: the old one may be in use) */
static void rt_as_room(RtBuf *buf, VkAccelerationStructureKHR *as, uint64_t *addr, const VkAccelerationStructureBuildSizesInfoKHR *sz, int top) {
    cmd_wait_all(); cmd_begin();
    if (*as) rt_DestroyAs(V.device, *as, NULL);
    rt_buf_free(buf);
    *buf = rt_buf(sz->accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, 0);
    VkAccelerationStructureCreateInfoKHR ci = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
    ci.buffer = buf->buf; ci.size = sz->accelerationStructureSize; ci.type = top ? VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR : VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    VKC(rt_CreateAs(V.device, &ci, NULL, as));
    VkAccelerationStructureDeviceAddressInfoKHR ai = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR}; ai.accelerationStructure = *as;
    *addr = rt_AsAddr(V.device, &ai);
}
static void rt_scratch_room(uint64_t need) {
    if (need <= H.scratch.size) return;
    cmd_wait_all(); cmd_begin();
    rt_buf_free(&H.scratch);
    H.scratch = rt_buf(need + need / 2, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, 0);
}
/* before a build: the capture's writes, the last build's use of the scratch, earlier rays */
static void rt_build_barrier(void) {
    rc_flush();
    fsr_barrier(VK_PIPELINE_STAGE_TRANSFORM_FEEDBACK_BIT_EXT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_TRANSFORM_FEEDBACK_WRITE_BIT_EXT | VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,
                VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR);
}
/* The bottom levels that changed, built again in ONE call (a call a structure cost 0.35 ms each on RADV: twelve shadow maps'
 * casters a frame were 4.5 ms): the pre-pass's over `tris` triangles (0: not this frame; the rays ask seen() of each hit) and
 * every shadow map's whose draws were captured since its last build (RtLight.dirty; opaque: the rays take every hit). */
static void rt_blas_all(uint32_t tris) {
    static VkAccelerationStructureGeometryKHR ge[RT_INST];
    static VkAccelerationStructureBuildGeometryInfoKHR b[RT_INST];
    static VkAccelerationStructureBuildRangeInfoKHR r[RT_INST];
    static const VkAccelerationStructureBuildRangeInfoKHR *pr[RT_INST];
    RtGeo *g[RT_INST];
    uint32_t n = 0;
    uint64_t scratch = 0;
    for (int i = -1; i < 64 && (i < 0 || g_rtl[i].t); i++) {
        RtGeo *q = i < 0 ? &H.geo : &g_rtl[i].geo;
        uint32_t t = i < 0 ? tris : g_rtl[i].dirty ? g_rtl[i].verts / 3 : 0;
        if (i >= 0) g_rtl[i].dirty = 0;
        if (!t) continue;
        memset(&ge[n], 0, sizeof ge[n]);
        ge[n].sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR; ge[n].geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR; ge[n].flags = i < 0 ? 0 : VK_GEOMETRY_OPAQUE_BIT_KHR;
        ge[n].geometry.triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR; ge[n].geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        ge[n].geometry.triangles.vertexData.deviceAddress = q->vb.addr; ge[n].geometry.triangles.vertexStride = 16; ge[n].geometry.triangles.indexType = VK_INDEX_TYPE_NONE_KHR;
        rt_as_fill(&b[n], &ge[n], 0);
        if (t > q->room) {
            uint32_t room = t + t / 2;
            VkAccelerationStructureBuildSizesInfoKHR sz = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
            ge[n].geometry.triangles.maxVertex = room * 3 - 1;
            rt_AsSizes(V.device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &b[n], &room, &sz);
            rt_as_room(&q->as_buf, &q->as, &q->as_addr, &sz, 0);
            q->room = room; q->scratch = (sz.buildScratchSize + 255) & ~255ull;
            if (i < 0) printf("nvn_vk_rt: the pre-pass's structure has room for %u triangles now: %.1f MB\n", room, (double)sz.accelerationStructureSize / 1048576.0);
        }
        ge[n].geometry.triangles.maxVertex = t * 3 - 1;
        r[n] = (VkAccelerationStructureBuildRangeInfoKHR){t, 0, 0, 0}; pr[n] = &r[n];
        q->tris = t; g[n] = q; scratch += q->scratch; n++;
    }
    if (!n) return;
    rt_scratch_room(scratch + 256);                /* + 256: its address is rounded up (minAccelerationStructureScratchOffsetAlignment is at most that) */
    uint64_t at = (H.scratch.addr + 255) & ~255ull;
    for (uint32_t i = 0; i < n; i++) { b[i].dstAccelerationStructure = g[i]->as; b[i].scratchData.deviceAddress = at; at += g[i]->scratch; }
    rt_build_barrier();
    rt_BuildAs(R.cmd, n, b, pr);
}
/* the top level, built again: the pre-pass's triangles (view space, ray mask 1: every ray) and the casters of the shadow maps
 * in use (world space, placed by the camera's view matrix; ray mask 2: the shadows' rays only) */
static void rt_tlas(void) {
    VkAccelerationStructureGeometryKHR gi = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    VkAccelerationStructureBuildGeometryInfoKHR b;
    uint64_t slot = (uint64_t)(F.frame & 3) * RT_INST * sizeof(VkAccelerationStructureInstanceKHR);      /* shortcut: four frames of instance lists; a GPU more than three frames behind would read a later frame's */
    VkAccelerationStructureInstanceKHR *in = (VkAccelerationStructureInstanceKHR *)((uint8_t *)H.inst.map + slot);
    uint32_t n = 0;
    memset(in, 0, RT_INST * sizeof *in);
    in[n].transform.matrix[0][0] = in[n].transform.matrix[1][1] = in[n].transform.matrix[2][2] = 1.0f; in[n].mask = 1;
    in[n].flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR; in[n].accelerationStructureReference = H.geo.as_addr; n++;
    H.casters = 0; H.cast_tris = 0;
    for (int i = 0; i < 64 && g_rtl[i].t && n < RT_INST; i++) {
        RtLight *l = &g_rtl[i];
        if (!l->geo.as || !l->geo.tris || l->alive < F.frame - 1 || !(rt_mode() & 2)) continue;
        memcpy(in[n].transform.matrix, H.cam.m, 48);      /* world to view: the first three rows */
        in[n].mask = 2; in[n].flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR; in[n].accelerationStructureReference = l->geo.as_addr; n++;
        H.casters++; H.cast_tris += l->geo.tris;
    }
    gi.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    gi.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR; gi.geometry.instances.data.deviceAddress = H.inst.addr + slot;
    rt_as_fill(&b, &gi, 1);
    if (!H.tlas) {
        uint32_t room = RT_INST;
        VkAccelerationStructureBuildSizesInfoKHR sz = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        rt_AsSizes(V.device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &b, &room, &sz);
        uint64_t unused;
        rt_as_room(&H.tlas_buf, &H.tlas, &unused, &sz, 1);
        H.tlas_scratch = sz.buildScratchSize;
    }
    rt_scratch_room(H.tlas_scratch + 256);
    VkAccelerationStructureBuildRangeInfoKHR r = {n, 0, 0, 0};
    const VkAccelerationStructureBuildRangeInfoKHR *pr = &r;
    b.dstAccelerationStructure = H.tlas; b.scratchData.deviceAddress = (H.scratch.addr + 255) & ~255ull;
    rt_build_barrier();
    rt_BuildAs(R.cmd, 1, &b, &pr);
    fsr_barrier(VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_SHADER_READ_BIT);
}
/* The noted draws of the shadow maps (H.cast, one frame's), once more: each into its map's own triangles, in world space; the
 * structures are built again with the frame's others (rt_blas_all). Once a frame, from rt_frame; before that when many have
 * come (a map's still part is drawn once, at loading, among many uploads: not kept waiting for a ring wrap), or when the frame
 * ended without a pre-pass. A map drawn in several goes within a frame keeps what the earlier ones gave. A map that is drawn
 * once and then only copied (the game keeps the still part of a light's shadow) keeps its structure. */
static void rt_cast_flush(void) {
    if (!H.cast.n) return;
    for (int i = 0; i < 64 && g_rtl[i].t; i++) { g_rtl[i].pend = 0; g_rtl[i].skip = 0; }
    for (int i = 0; i < H.cast.n; i++) {
        RtLight *l = H.cast.d[i].l;
        if (l->drawn != H.cast_frame) { l->drawn = H.cast_frame; l->verts = 0; }
        l->pend += H.cast.d[i].d.count * H.cast.d[i].d.inst;
    }
    pass_end(); cmd_begin();
    pt_mark(1, 1, 0, 0x11d, 0, 0, 1);              /* HL_VK_PASSTIME: a kind of its own (0x11a the frame's structure, 0x11b the occlusion, 0x11c a light, 0x11d the casters) */
    for (int i = 0; i < 64 && g_rtl[i].t; i++) {
        RtLight *l = &g_rtl[i];
        uint64_t need = ((uint64_t)l->verts + l->pend) * 16;
        if (!l->pend || need <= l->geo.vb.size) continue;
        if (l->verts) { l->skip = 1; H.over++; continue; }      /* (a later go that does not fit: shortcut, left out until the map is drawn from its start again) */
        cmd_wait_all(); cmd_begin();
        rt_buf_free(&l->geo.vb);
        l->geo.vb = rt_buf(need + need / 2, VK_BUFFER_USAGE_TRANSFORM_FEEDBACK_BUFFER_BIT_EXT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, 0);
    }
    rt_capture(&H.cast, NULL, 0, NULL);
    for (int i = 0; i < 64 && g_rtl[i].t; i++) if (g_rtl[i].pend && !g_rtl[i].skip) { g_rtl[i].dirty = 1; g_rtl[i].alive = H.cast_frame; }
    H.cast.n = 0; H.cast.verts = 0;
}

/* one pass (0 trace, 1 blur, 2 a light's shadow) into `out` of w x h; kn bytes of constants */
static void rt_dispatch(int p, VkImageView dep, VkImageLayout dl, VkImageView gao, VkImageLayout gl, VkImageView gb, VkImageLayout gbl, VkImageView out, int ow, int oh, const float *k, uint32_t kn, const uint32_t *rect) {      /* rect: groups x, y, across, down (a light's shadow); NULL: all of it */
    VkWriteDescriptorSet w[7];
    VkImageView ta = H.img[RT_A].vt ? H.img[RT_A].all : out;      /* (a light's shadow before the first occlusion run: any image of ours) */
    VkDescriptorImageInfo ii[5] = {{H.smp, dep, dl}, {H.smp, gao, gl}, {H.smp, ta, VK_IMAGE_LAYOUT_GENERAL}, {VK_NULL_HANDLE, out, VK_IMAGE_LAYOUT_GENERAL}, {H.smp, gb, gbl}};
    VkDescriptorBufferInfo bi = {H.geo.vb.buf, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSetAccelerationStructureKHR as = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
    as.accelerationStructureCount = 1; as.pAccelerationStructures = &H.tlas;
    memset(w, 0, sizeof w);
    for (uint32_t i = 0; i < 7; i++) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[i].dstBinding = i; w[i].descriptorCount = 1;
        w[i].descriptorType = i < 3 || i == 6 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : i == 3 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : i == 4 ? VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        if (i < 4) w[i].pImageInfo = &ii[i]; else if (i == 4) w[i].pNext = &as; else if (i == 5) w[i].pBufferInfo = &bi; else w[i].pImageInfo = &ii[4];
    }
    if (p == 1) { ii[0] = ii[2]; ii[1] = ii[2]; }  /* the blur reads only `ta`: the other bindings still name an image */
    vkCmdBindPipeline(R.cmd, VK_PIPELINE_BIND_POINT_COMPUTE, H.pipe[p]);
    vkCmdPushDescriptorSetKHR(R.cmd, VK_PIPELINE_BIND_POINT_COMPUTE, H.pl, 0, 7, w);
    vkCmdPushConstants(R.cmd, H.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, kn, k);
    if (rect) { rc_flush(); rt_DispatchBase(R.cmd, rect[0], rect[1], 0, rect[2], rect[3], 1); }
    else vkCmdDispatch(R.cmd, (uint32_t)(ow + 7) / 8, (uint32_t)(oh + 7) / 8, 1);
    fsr_barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT);
}

/* a view of a game image for our passes (level 0, the depth aspect of a depth image) */
static VkImageView rt_view(Tex *t, VTex *vt) {
    EView e;
    eview_of(t, vt, NULL, &e); e.lvl0 = 0; e.nlvl = 1; e.dsmode = 0; e.swz[0] = 2; e.swz[1] = 3; e.swz[2] = 4; e.swz[3] = 5;
    return vt_view(vt, &e, DIM_2D, 0);
}
/* once a frame, at the first draw that samples the pre-pass's depth (the pre-pass is over: a light, or the game's occlusion):
 * the noted draws into the buffer, both structures built. H.built says the frame has its structure. */
static void rt_frame(void) {
    H.built = -1;
    if (!R.cam_seq || !H.main.n || !H.main.verts) return;
    H.cam = game_cam_ring[R.cam_seq & 15u];
    const float *m = H.cam.m;                      /* [0..15] view, [16..31] the jittered projection as the vertex stages have it, [48..63] inverse view */
    if (!(m[28] == 0.0f && m[29] == 0.0f && m[30] < -0.5f && m[31] == 0.0f)) return;      /* not a perspective camera */
    double pm[16], inv[16]; float ip[16];
    for (int i = 0; i < 16; i++) pm[i] = m[16 + i];
    fsr_inv4(pm, inv);
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) ip[c * 4 + r] = (float)inv[r * 4 + c];      /* column major */
    rt_cast_flush();                               /* the shadow maps' draws of this frame */
    pass_end(); cmd_begin();
    pt_mark(1, 1, 0, 0x11a, 0, 0, 1);      /* HL_VK_PASSTIME: a kind of its own, "format 0x11a" */
    if (!H.none.vt) {                              /* 1 x 1 of 2.0: what a light's stage reads when its light has no ray-traced shadow */
        fsr_img(&H.none, VK_FORMAT_R16G16_SFLOAT, 1, 1, 1, 1);
        VkClearColorValue cv; cv.float32[0] = cv.float32[1] = 2.0f; cv.float32[2] = cv.float32[3] = 0.0f;
        VkImageSubresourceRange rg = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(R.cmd, H.none.vt->img, VK_IMAGE_LAYOUT_GENERAL, &cv, 1, &rg);
    }
    uint32_t verts = rt_capture(&H.main, H.geo.vb.buf, 0, ip);
    if (!verts && !H.geo.as) return;
    if (verts) H.built_verts = verts;
    rt_blas_all(verts / 3);
    rt_tlas();
    H.built = F.frame;
}

/* the game's occlusion image takes the traced one, before the first material draw that samples it */
static void rt_run(void) {
    H.ran = F.frame;
    if (H.built != F.frame) return;
    const float *m = H.cam.m;
    uint32_t verts = H.built_verts;
    VTex *vd = vt_get(H.depth), *va = vt_get(H.ao), *vg = H.gbuf && !H.gbuf->dead ? vt_get(H.gbuf) : NULL;
    if (!vd || !va || !vg || !fmt_supported(va->fmt, VK_FORMAT_FEATURE_BLIT_DST_BIT)) return;
    pass_end(); cmd_begin();
    pt_mark(1, 1, 0, 0x11b, 0, 0, 1);
    if (va->w != H.w || va->h != H.h) {
        for (int i = 0; i < RT_N; i++) { if (H.img[i].vt) vt_garbage(H.img[i].vt); fsr_img(&H.img[i], VK_FORMAT_R16G16_SFLOAT, va->w, va->h, 1, 1); }
        H.w = va->w; H.h = va->h;
    }
    float k[16] = {m[16], m[21], m[18], m[22], m[26], m[27], (float)(F.frame % 64), rt_env("HL_RT_DEBUG", 0.0f), (float)H.w, (float)H.h, rt_env("HL_RT_RAYS", 8.0f), 0.0f,
                   rt_env("HL_RT_RADIUS", 1.0f), rt_env("HL_RT_POWER", 1.0f), 0.0f, 0.0f};
    VkImageView dv = rt_view(H.depth, vd), av = rt_view(H.ao, va), gv = rt_view(H.gbuf, vg);
    vt_layout(vd, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); vt_layout(va, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); vt_layout(vg, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    fsr_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT);      /* last frame's reads of our images */
    rt_dispatch(0, dv, vd->layout, av, va->layout, gv, vg->layout, H.img[RT_A].lvl[0], H.w, H.h, k, 64, NULL);
    rt_dispatch(1, dv, vd->layout, av, va->layout, gv, vg->layout, H.img[RT_B].lvl[0], H.w, H.h, k, 64, NULL);
    {   /* TEST ONLY: HL_RT_DUMP=<run>: that run's traced and blurred images (2 x half float a pixel) as rt_<name>_<w>x<h>.bin in HL_SHOT_DIR. One GPU wait. */
        static LONG64 at = -2;
        if (at == -2) at = getenv("HL_RT_DUMP") ? atoll(getenv("HL_RT_DUMP")) : -1;
        if (at >= 0 && H.runs >= at) {
            VMem dm[RT_N]; VkBuffer db[RT_N];
            VkBufferImageCopy c; memset(&c, 0, sizeof c);
            c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1; c.imageExtent.width = (uint32_t)H.w; c.imageExtent.height = (uint32_t)H.h; c.imageExtent.depth = 1;
            for (int i = 0; i < RT_N; i++) { db[i] = vbuf_new((uint64_t)H.w * H.h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &dm[i]); vkCmdCopyImageToBuffer(R.cmd, H.img[i].vt->img, VK_IMAGE_LAYOUT_GENERAL, db[i], 1, &c); }
            VMem vm; VkBuffer vbh = vbuf_new((uint64_t)verts * 16 + 16, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &vm);      /* and the triangles, as rt_verts.bin */
            VkBufferCopy bc = {0, 0, (uint64_t)verts * 16};
            if (verts) { vkCmdCopyBuffer(R.cmd, H.geo.vb.buf, vbh, 1, &bc); }
            fsr_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
            cmd_wait_all();
            {   char path[MAX_PATH]; snprintf(path, sizeof path, "%s/rt_verts.bin", getenv("HL_SHOT_DIR") ? getenv("HL_SHOT_DIR") : ".");
                FILE *f = fopen(path, "wb");
                if (f) { fwrite(vm.map, 16, verts, f); fclose(f); }
                vkDestroyBuffer(V.device, vbh, NULL); vmem_free(vm); }
            for (int i = 0; i < RT_N; i++) {
                char path[MAX_PATH]; snprintf(path, sizeof path, "%s/rt_%s_%dx%d.bin", getenv("HL_SHOT_DIR") ? getenv("HL_SHOT_DIR") : ".", i ? "blur" : "trace", H.w, H.h);
                FILE *f = fopen(path, "wb");
                if (f) { fwrite(dm[i].map, 4, (size_t)H.w * H.h, f); fclose(f); }
                vkDestroyBuffer(V.device, db[i], NULL); vmem_free(dm[i]);
            }
            printf("nvn_vk_rt: TEST: run %lld dumped (%dx%d, %u triangles), projection rows:", (long long)H.runs, H.w, H.h, verts / 3);
            for (int i = 16; i < 32; i++) printf(" %.5f", (double)m[i]);
            printf("\n");
            at = -1; cmd_begin();
        }
    }
    vt_layout(va, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageBlit b; memset(&b, 0, sizeof b);
    b.srcSubresource.aspectMask = b.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; b.srcSubresource.layerCount = b.dstSubresource.layerCount = 1;
    b.srcOffsets[1].x = b.dstOffsets[1].x = H.w; b.srcOffsets[1].y = b.dstOffsets[1].y = H.h; b.srcOffsets[1].z = b.dstOffsets[1].z = 1;
    vkCmdBlitImage(R.cmd, H.img[RT_B].vt->img, VK_IMAGE_LAYOUT_GENERAL, va->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_NEAREST);
    if (H.runs++ == 0) printf("nvn_vk_rt: first occlusion run: %d draws, %u triangles, occlusion image %dx%d, projection %.3f %.3f, depth terms %.5f %.5f\n", H.main.n, verts / 3, H.w, H.h, (double)m[16], (double)m[21], (double)m[26], (double)m[27]);
}

/* before a shadowed light's draw (its stage is the rt_shadow_text one): that light's shadow, traced into H.mask */
static void rt_light(VStage *fs) {
    Tex *sm = NULL;
    for (int i = 0; i < fs->nsmp && !sm; i++) {
        Tex *t = NULL; View view; SamplerParams sp;
        if (fs->smp[i].shadow && fs->smp[i].unit < 32 && (nvn_front_handle(R.tpool, R.spool, R.nvn_tex[1][fs->smp[i].unit], &t, &view, &sp) & 1) && t && !t->dead && t->b.format == 0x32) sm = t;
    }
    RtLight *l = sm ? rt_light_of(sm, 0) : NULL;
    VTex *vc = vt_get(R.col[0].tex), *vd = vt_get(H.depth), *vg = H.gbuf && !H.gbuf->dead ? vt_get(H.gbuf) : NULL;
    if (!l || !vc || !vd || !vg) { H.nolight++; return; }
    l->alive = F.frame;                            /* its casters, and those of the map it is a copy of, stay in the top level */
    { RtLight *sl = l->src ? rt_light_of(l->src, 0) : NULL; if (sl) sl->alive = F.frame; }
    double lvp[16], inv[16];
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) lvp[r * 4 + c] = l->vp[c * 4 + r];      /* the game's matrices are for row vectors */
    fsr_inv4(lvp, inv);
    if (fabs(inv[14]) < 1e-9 || fabs(inv[15]) < 1e-9) { H.nolight++; return; }      /* shortcut: a light without a place (orthographic: a sun) keeps its shadow map */
    double eye[3] = {inv[2] / inv[14], inv[6] / inv[14], inv[10] / inv[14]};       /* inverse x (0, 0, 1, 0): the point every ray of the light leaves from */
    double nr[3] = {inv[3] / inv[15] - eye[0], inv[7] / inv[15] - eye[1], inv[11] / inv[15] - eye[2]};      /* the middle of its near plane */
    const float *m = H.cam.m;
    float k[32] = {m[16], m[21], m[18], m[22], m[26], m[27], (float)(F.frame % 64), rt_env("HL_RT_DEBUG", 0.0f), (float)vc->w, (float)vc->h, rt_env("HL_RT_SHADOW_RAYS", 2.0f), rt_env("HL_RT_SHADOW_SOFT", 0.03f)};
    for (int r = 0; r < 3; r++) k[12 + r] = (float)(m[r * 4] * eye[0] + m[r * 4 + 1] * eye[1] + m[r * 4 + 2] * eye[2] + m[r * 4 + 3]);
    k[15] = (float)sqrt(nr[0] * nr[0] + nr[1] * nr[1] + nr[2] * nr[2]);
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { double v = 0; for (int i = 0; i < 4; i++) v += lvp[r * 4 + i] * m[48 + i * 4 + c]; k[16 + c * 4 + r] = (float)v; }      /* light clip from view, column major */
    /* the light's part of the picture: the eight corners of its frustum, seen by the camera (one behind the camera: all of it) */
    uint32_t rect[4] = {0, 0, (uint32_t)(vc->w + 7) / 8, (uint32_t)(vc->h + 7) / 8};
    {   double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9; int all = 0;
        for (int i = 0; i < 8 && !all; i++) {
            double cl[4] = {i & 1 ? 1.0 : -1.0, i & 2 ? 1.0 : -1.0, i & 4 ? 1.0 : 0.0, 1.0}, wd[4], v[3];
            for (int r = 0; r < 4; r++) wd[r] = inv[r * 4] * cl[0] + inv[r * 4 + 1] * cl[1] + inv[r * 4 + 2] * cl[2] + inv[r * 4 + 3];
            if (fabs(wd[3]) < 1e-12) { all = 1; break; }
            for (int r = 0; r < 3; r++) v[r] = (m[r * 4] * wd[0] + m[r * 4 + 1] * wd[1] + m[r * 4 + 2] * wd[2]) / wd[3] + m[r * 4 + 3];
            if (-v[2] < 0.1) { all = 1; break; }
            double sx = ((m[16] * v[0] / -v[2] - m[18]) * 0.5 + 0.5) * vc->w, sy = (0.5 - (m[21] * v[1] / -v[2] - m[22]) * 0.5) * vc->h;
            if (sx < x0) x0 = sx; if (sx > x1) x1 = sx; if (sy < y0) y0 = sy; if (sy > y1) y1 = sy;
        }
        if (!all) {
            if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > vc->w) x1 = vc->w; if (y1 > vc->h) y1 = vc->h;
            if (x1 <= x0 || y1 <= y0) { H.lights_frame++; return; }      /* not in the picture: the 1 x 1 answer stands, nothing of it is drawn */
            rect[0] = (uint32_t)x0 / 8; rect[1] = (uint32_t)y0 / 8; rect[2] = ((uint32_t)x1 + 7) / 8 - rect[0]; rect[3] = ((uint32_t)y1 + 7) / 8 - rect[1];
            if (!rect[2]) rect[2] = 1; if (!rect[3]) rect[3] = 1;
        }
    }
    pass_end(); cmd_begin();
    pt_mark(1, 1, 0, 0x11c, 0, 0, 1);
    if (!H.mask.vt || vc->w != H.mw || vc->h != H.mh) { if (H.mask.vt) vt_garbage(H.mask.vt); fsr_img(&H.mask, VK_FORMAT_R16G16_SFLOAT, vc->w, vc->h, 1, 1); H.mw = vc->w; H.mh = vc->h; }
    if (vd->layout != VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL && vd->layout != VK_IMAGE_LAYOUT_GENERAL) vt_layout(vd, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (vg->layout != VK_IMAGE_LAYOUT_GENERAL) vt_layout(vg, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    fsr_barrier(VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT);      /* the light before read it */
    {   VkClearColorValue cv; cv.float32[0] = cv.float32[1] = 1.0f; cv.float32[2] = cv.float32[3] = 0.0f;      /* lit, where the rectangle does not reach */
        VkImageSubresourceRange rg = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        fsr_barrier(VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
        vkCmdClearColorImage(R.cmd, H.mask.vt->img, VK_IMAGE_LAYOUT_GENERAL, &cv, 1, &rg);
        fsr_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT); }
    VkImageView dv = rt_view(H.depth, vd), gv = rt_view(H.gbuf, vg);
    rt_dispatch(2, dv, vd->layout, dv, vd->layout, gv, vg->layout, H.mask.lvl[0], vc->w, vc->h, k, 128, rect);
    g_rt_mask_view = H.mask.all;
    H.lights_frame++;
}

/* nvn_vk_draw.c draw_prepare, every draw, before its textures (may end the pass):
 *  - a shadow map's draws name the light's camera (c3 of the pass: one view-projection), a copy of a shadow map takes its source's;
 *  - the first draw that samples the pre-pass's depth: the frame's structure (rt_frame);
 *  - a light's draw whose stage looks a shadow map up: the stage is marked (its next translation is rt_shadow_text's), and from
 *    then on each of its draws gets its light's shadow traced first (rt_light);
 *  - the game's occlusion pass names its image; the first draw into the scene that samples it runs rt_run.
 * potential: a draw the GPU may cull (only the bindings are set). */
static void rt_draw(VStage *fs, int potential) {
    g_rt_mask_view = VK_NULL_HANDLE;
    if (!rt_on()) return;
    Tex *c = R.ncol >= 1 ? R.col[0].tex : NULL;
    int shadow_map = !R.ncol && R.depth.tex && R.depth.tex->b.format == 0x32;
    if (H.cast.n && !potential && (H.cast_frame != F.frame || (!shadow_map && H.cast.n >= 64))) rt_cast_flush();      /* an earlier frame's, or many: not kept for rt_frame */
    if (shadow_map) {
        RtLight *l = R.ubo[0][0].addr && R.ubo[0][0].size >= 64 ? rt_light_of(R.depth.tex, 1) : NULL;
        if (l) memcpy(l->vp, P(R.ubo[0][0].addr), 64);
        return;
    }
    if (!fs) return;
    if (R.ncol == 1 && !R.depth.tex && c && c->b.format == 0x32) {
        for (int i = 0; i < fs->nsmp; i++) {
            Tex *t = NULL; View view; SamplerParams sp; RtLight *src;
            if (fs->smp[i].unit < 32 && (nvn_front_handle(R.tpool, R.spool, R.nvn_tex[1][fs->smp[i].unit], &t, &view, &sp) & 1) && t && t != c && t->b.format == 0x32 && (src = rt_light_of(t, 0)) != NULL) {
                RtLight *dst = rt_light_of(c, 1);
                src->alive = F.frame;              /* the still part of a light's shadow: drawn once, copied every frame */
                if (dst) { memcpy(dst->vp, src->vp, 64); dst->src = t; }
                break;
            }
        }
        return;
    }
    int patched = H.none.vt && R.prog[1] && R.prog[1]->st[1].rtsh;
    if (patched) { g_rt_mask_view = H.none.all; g_rt_mask_smp = H.lin; }      /* whatever follows, unit 31 names an image */
    if (potential || H.frame != F.frame || !H.depth || H.depth->dead) return;
    if (H.tried != F.frame && fsr_reads_vt(fs, H.depth, H.depth->vk)) { H.tried = F.frame; rt_frame(); }
    if (R.ncol == 1 && !R.depth.tex && c->b.format == 0x1 && c->b.width * 2 == H.depth->b.width && H.ao_frame != F.frame) {      /* R8 at half the scene's size, reading the pre-pass's R32UI */
        for (int i = 0; i < fs->nsmp; i++) {
            Tex *t = NULL; View view; SamplerParams sp;
            if (fs->smp[i].unit < 32 && (nvn_front_handle(R.tpool, R.spool, R.nvn_tex[1][fs->smp[i].unit], &t, &view, &sp) & 1) && t && !t->dead && t->b.format == 0xb && t->b.width == H.depth->b.width) { H.ao = c; H.ao_frame = F.frame; break; }
        }
        return;
    }
    if (c && c->b.format == 0x3f && R.depth.tex == H.depth && H.built == F.frame && (rt_mode() & 2)) {      /* a light: R11G11B10F with the scene's depth */
        int sh = 0;
        for (int i = 0; i < fs->nsmp; i++) sh |= fs->smp[i].shadow;
        if (sh && patched) { rt_light(fs); return; }
        if (sh && H.none.vt && H.gbuf && fsr_reads_vt(fs, H.gbuf, H.gbuf->vk)) { R.prog[1]->st[1].rtsh = 1;      /* (a light reads the pre-pass's normals; a material with a shadow map of its own does not) */ R.prog[1]->st[1].vk = NULL; H.marked++; return; }
    }
    if (H.ran == F.frame || H.ao_frame != F.frame || R.depth.tex != H.depth || !H.ao || H.ao->dead || !H.ao->vk || !(rt_mode() & 1)) return;
    if (fsr_reads_vt(fs, H.ao, H.ao->vk)) rt_run();
}

static void rt_present(void) {                     /* a frame ends (before fsr_present counts it) */
    H.lights = H.lights_frame; H.lights_frame = 0;
    if (rt_on()) {                                 /* F6: the next of both, occlusion only, shadows only, off */
        static const char *const name[4] = {" - ray tracing OFF", " - ray tracing: occlusion", " - ray tracing: shadows", " - ray tracing: occlusion + shadows"};
        rt_mode();
        if (InterlockedExchange(&pcmenu_rt_key, 0)) { g_rt_mode = g_rt_mode == 3 ? 1 : g_rt_mode == 1 ? 2 : g_rt_mode == 2 ? 0 : 3; printf("nvn_vk_rt: F6 at frame %lld:%s\n", (long long)F.frame, name[g_rt_mode] + 2); fflush(stdout); }
        display_title_note = name[g_rt_mode];
    }
    if (rt_on() && H.ok == 1 && F.frame % 600 == 599) {
        printf("nvn_vk_rt: shadows: %d lights traced last frame, %d light stages take the mask, %d light draws without a known light in the window; casters: %d shadow maps' in the top level, %u triangles\n", H.lights, H.marked, H.nolight, H.casters, H.cast_tris); H.nolight = 0;
        printf("nvn_vk_rt: %lld runs in %lld frames; last frame %d draws, %u triangles; capture pipelines %d (%d stages cannot be captured); draws left out %lld, over the buffer %lld, frames kept for a ring wrap %lld\n",
               (long long)H.runs, (long long)F.frame + 1, H.main.n, H.main.verts / 3, H.pipes, H.bad, (long long)H.left_out, (long long)H.over, (long long)H.stale);
        H.left_out = H.over = 0;
    }
}
static void rt_shutdown(void) {                    /* the GPU is idle (its images went with g_vtex_all) */
    if (H.ok != 1) return;
    for (int i = 0; i < 4096; i++) if (g_rtp[i].p) vkDestroyPipeline(V.device, g_rtp[i].p, NULL);
    memset(g_rtp, 0, sizeof g_rtp);
    if (H.tlas) rt_DestroyAs(V.device, H.tlas, NULL);
    if (H.geo.as) rt_DestroyAs(V.device, H.geo.as, NULL);
    for (int i = 0; i < 64; i++) { if (g_rtl[i].geo.as) rt_DestroyAs(V.device, g_rtl[i].geo.as, NULL); rt_buf_free(&g_rtl[i].geo.vb); rt_buf_free(&g_rtl[i].geo.as_buf); }
    memset(g_rtl, 0, sizeof g_rtl);
    rt_buf_free(&H.geo.vb); rt_buf_free(&H.geo.as_buf); rt_buf_free(&H.tlas_buf); rt_buf_free(&H.scratch); rt_buf_free(&H.inst);
    for (int p = 0; p < 3; p++) vkDestroyPipeline(V.device, H.pipe[p], NULL);
    vkDestroyPipelineLayout(V.device, H.pl, NULL); vkDestroyPipelineLayout(V.device, H.cap_pl, NULL);
    vkDestroyDescriptorSetLayout(V.device, H.dl, NULL); vkDestroyDescriptorSetLayout(V.device, H.cap_dl, NULL);
    vkDestroySampler(V.device, H.smp, NULL); vkDestroySampler(V.device, H.lin, NULL);
    free(H.main.d); free(H.cast.d);
    memset(&H, 0, sizeof H);
}
