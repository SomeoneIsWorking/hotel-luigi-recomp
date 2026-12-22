/* What pcmenu.c draws on the screen (Vulkan; included by nvn_vk.c after nvn_vk_draw.c): the first-start screen, a screen over the
 * held game, the overlay and the debug list. They are BGRA pixels, copied over the presented picture (after the game's frame
 * and the bars, never into the game's textures) at the size of the window.
 *   - nvn_vk_pcmenu_job: a job of the render thread, posted for a new picture size or, by a covering screen, about 60 times a
 *     second: that screen's pixels when they changed, then the game's last picture presented again under them.
 *   - pcm_vk_draw: in every present; one read while nothing is shown.
 *   - HL_PCMENU_SHOT=<folder> (test aid): what is shown is saved as pcmenu_<n>.bmp (needs swapchain images with TRANSFER_SRC;
 *     the log says when they have none), what moves all the time twice a second. */
int pcmenu_panel_size(int W, int H, int r[4], unsigned *gen);      /* 0 = nothing; r = x, y, w, h in the window's pixels */
void pcmenu_panel_read(void *dst, int w, int h);
int pcmenu_take_work(void);                        /* 1: the picture's size is to be made again */
#define PCM_STG_N 2                                /* double-buffered staging so 1 Hz performance overlay updates do not drain the GPU */
typedef struct { VkBuffer buf; VMem mem; uint64_t size, serial; } PcmStg;
static struct { PcmStg stg[PCM_STG_N]; int cur; unsigned gen; int r[4], ready, panel; } g_pcm;      /* panel: whose pixels these are (pcmenu_kind) */
static struct { VkBuffer buf; VMem mem; uint64_t size; int w, h, pending, n, said; } g_pcm_shot;
#ifdef NSLOT
static void pcm_stg_wait(uint64_t serial) {
    if (!serial || serial <= R.done) return;
    for (int i = 0; i < NSLOT; i++)
        if (R.slot[i].pending && vkGetFenceStatus(V.device, R.slot[i].fence) == VK_SUCCESS)
            slot_wait(&R.slot[i]);
    if (serial > R.done) cmd_wait_all();
}
static uint64_t pcm_cmd_serial(void) { return R.serial + 1; }
#else
static void pcm_stg_wait(uint64_t serial) { if (serial) cmd_wait_all(); }
static uint64_t pcm_cmd_serial(void) { return 1; }
#endif

static void pcm_shot_write(void) {                 /* the picture copied by the last present (the GPU has finished: cmd_wait_all) */
    if (g_pcm_shot.pending != 1) return;           /* (-1: a picture asked for, not yet copied by a present) */
    g_pcm_shot.pending = 0;
    char path[300];
    snprintf(path, sizeof path, "%s/pcmenu_%03d.bmp", getenv("HL_PCMENU_SHOT"), g_pcm_shot.n++);
    BmpJob *j = malloc(sizeof *j);
    uint8_t *px = malloc((size_t)g_pcm_shot.w * g_pcm_shot.h * 4);
    if (!j || !px) { free(j); free(px); return; }
    memcpy(px, g_pcm_shot.mem.map, (size_t)g_pcm_shot.w * g_pcm_shot.h * 4);
    snprintf(j->path, sizeof j->path, "%s", path); j->px = px; j->w = g_pcm_shot.w; j->h = g_pcm_shot.h; j->bgr = 1;
    InterlockedIncrement(&g_bmp_pending);
    bmp_write_thread(j);
}
void nvn_vk_pcmenu_job(void *arg) {
    (void)arg;
    if (!V.alive) return;
    int work = pcmenu_take_work();
    if (work) { cmd_wait_all(); rs_apply(); }
    pcm_upload(!work && !g_pcm_shot.pending);
    if (g_pcm_last.win && pcmenu_kind() == COVER) vk_present2(&g_pcm_last, 1);
}
/* the pixels into the staging buffer when they changed (render thread) */
static void pcm_upload(int wait) {
    int r[4];
    unsigned gen;
    if (g_pcm_shot.pending == 1) { cmd_wait_all(); pcm_shot_write(); }
    if (!V.extent.width || !V.extent.height) return;
    if (pcmenu_panel_size((int)V.extent.width, (int)V.extent.height, r, &gen) && (gen != g_pcm.gen || !g_pcm.ready)) {
        int kind = pcmenu_kind(), next = g_pcm.cur ^ 1;
        PcmStg *st = &g_pcm.stg[next];
        uint64_t need = (uint64_t)r[2] * (uint64_t)r[3] * 4;
        if (wait) pcm_stg_wait(st->serial);                             /* only wait if THIS staging slot is still in flight */
        if (need > st->size) {
            if (st->buf) { vkDestroyBuffer(V.device, st->buf, NULL); vmem_free(st->mem); }
            st->buf = vbuf_new(need, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &st->mem); st->size = need; st->serial = 0;
        }
        pcmenu_panel_read(st->mem.map, r[2], r[3]);
        g_pcm.cur = next;
        memcpy(g_pcm.r, r, sizeof r); g_pcm.gen = gen; g_pcm.ready = 1; g_pcm.panel = kind;
        static ULONGLONG shot_at;                          /* these move all the time: twice a second */
        if (getenv("HL_PCMENU_SHOT") && (kind == OVERLAY || GetTickCount64() - shot_at >= 500)) { g_pcm_shot.pending = -1; shot_at = GetTickCount64(); }       /* the next present */
    }
}
static void pcm_vk_draw(VkImage tgt) {
    if (!g_pcm.ready || g_pcm.panel != pcmenu_kind()) return;      /* (not another screen's pixels before the next job) */
    int W = (int)V.extent.width, H = (int)V.extent.height, *r = g_pcm.r;
    if (r[0] < 0 || r[1] < 0 || r[0] + r[2] > W || r[1] + r[3] > H) return;      /* made for another window size: the next job makes it again */
    VkBufferImageCopy c;
    memset(&c, 0, sizeof c);
    c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1;
    c.imageOffset.x = r[0]; c.imageOffset.y = r[1]; c.imageExtent.width = (uint32_t)r[2]; c.imageExtent.height = (uint32_t)r[3]; c.imageExtent.depth = 1;
    PcmStg *st = &g_pcm.stg[g_pcm.cur];
    xfer_wait();                                   /* over the blit of the game's picture */
    vkCmdCopyBufferToImage(R.cmd, st->buf, tgt, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    st->serial = pcm_cmd_serial();
    if (g_pcm_shot.pending == -1) {
        g_pcm_shot.pending = 0;
        if (V.hdr || !g_sc_src) { if (!g_pcm_shot.said++) printf("pcmenu: HL_PCMENU_SHOT: the swapchain images cannot be read (no TRANSFER_SRC, or HDR): no picture\n"); return; }
        uint64_t need = (uint64_t)W * H * 4;
        if (need > g_pcm_shot.size) {
            if (g_pcm_shot.buf) { vkDestroyBuffer(V.device, g_pcm_shot.buf, NULL); vmem_free(g_pcm_shot.mem); }
            g_pcm_shot.buf = vbuf_new(need, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &g_pcm_shot.mem); g_pcm_shot.size = need;
        }
        image_barrier(tgt, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        c.imageOffset.x = c.imageOffset.y = 0; c.imageExtent.width = (uint32_t)W; c.imageExtent.height = (uint32_t)H;
        vkCmdCopyImageToBuffer(R.cmd, tgt, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, g_pcm_shot.buf, 1, &c);
        image_barrier(tgt, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        g_pcm_shot.w = W; g_pcm_shot.h = H; g_pcm_shot.pending = 1;      /* written by the next job, after its wait */
    }
}
static void pcm_vk_free(void) {                    /* the shutdown, the device idle */
    for (int i = 0; i < PCM_STG_N; i++) if (g_pcm.stg[i].buf) {
        vkDestroyBuffer(V.device, g_pcm.stg[i].buf, NULL); vmem_free(g_pcm.stg[i].mem);
        g_pcm.stg[i].buf = VK_NULL_HANDLE; g_pcm.stg[i].size = g_pcm.stg[i].serial = 0;
    }
    if (g_pcm_shot.buf) { vkDestroyBuffer(V.device, g_pcm_shot.buf, NULL); vmem_free(g_pcm_shot.mem); g_pcm_shot.buf = VK_NULL_HANDLE; }
}
