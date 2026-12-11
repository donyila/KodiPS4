/*
 * KodiPS4 - Stage D: native GNM triangle proof-of-concept
 *
 * Renders one triangle with three distinguishable vertex colours on a dark
 * background through the native PS4 GNM path, using precompiled PSBC shaders.
 * Ported from PS4-OpenGNM/freegnm-examples/triangle.
 *
 * Checkpoints are shown on a CPU-rendered diagnostic screen (VideoOut) and
 * logged to /dev/klog with the prefix "stage-gnm:".
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>

#include <orbis/Pigletv2VSH.h>
#include <orbis/libkernel.h>
#include <orbis/SystemService.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/VideoOut.h>

#include <orbis/_types/kernel.h>
#include <orbis/_types/pad.h>
#include <orbis/_types/user.h>
#include <orbis/_types/video.h>

#include "font8x8.h"
#include "displayctx.h"
#include "memalloc.h"
#include "misc.h"

#include "gnm/drawcommandbuffer.h"
#include "gnm/gpuaddr/gpuaddr.h"
#include "gnm/platform.h"

#include "u/utility.h"

#define APP_NAME        "KodiPS4 Stage D GNM Test"
#define APP_VERSION     "0.1.0"
#define APP_BUILD_DATE  __DATE__ " " __TIME__

#ifndef APP_CONTENT_ID
#define APP_CONTENT_ID  "IV0000-KODI00004_00-KODIGNMTEST00001"
#endif

/* Display */
#define FRAME_WIDTH     1920
#define FRAME_HEIGHT    1080
#define FRAME_DEPTH     4
#define FRAME_BUFFERS   2
#define FRAME_BYTES     (FRAME_WIDTH * FRAME_HEIGHT * FRAME_DEPTH)
#define DIRECT_ALIGN    0x200000

#define PIXEL_FORMAT    0x80000000
#define TILING_MODE     1
#define ASPECT_RATIO    0

/* Colours, A8B8G8R8 */
#define COL_BG          0xFF101820u
#define COL_PANEL       0xFF1C2630u
#define COL_TEXT        0xFFF0F0F0u
#define COL_DIM         0xFF8FA0B0u
#define COL_ACCENT      0xFF4FA3FFu
#define COL_GOOD        0xFF60D080u
#define COL_BAD         0xFFFF6060u
#define COL_BUSY        0xFFF0D040u

#define CK_MAX   40
#define CK_PENDING  0
#define CK_RUNNING  1
#define CK_OK       2
#define CK_FAIL     3
#define CK_SKIP     4

typedef struct {
    char    name[48];
    int     state;
    int32_t rc;
} Checkpoint;

static Checkpoint g_ck[CK_MAX];
static int        g_ck_count;
static int        g_screen_ready = 0;
static char       g_last_line[96] = "";

/* VideoOut state */
static int          g_video = -1;
static OrbisKernelEqueue g_flip_queue = 0;
static void        *g_video_mem = NULL;
static off_t        g_direct_off = 0;
static size_t       g_direct_size = 0;
static uint32_t    *g_buffers[FRAME_BUFFERS] = { NULL, NULL };
static int          g_active = 0;
static int          g_fb_ready = 0;
static int64_t      g_flip_id = 0;

/* klog */
static int g_klog = -1;
static void log_open(void) { g_klog = open("/dev/klog", O_WRONLY | O_APPEND); if (g_klog < 0) g_klog = -1; }
static void log_msg(const char *fmt, ...) {
    char line[320]; va_list a; int n;
    va_start(a, fmt); n = vsnprintf(line, sizeof(line), fmt, a); va_end(a);
    if (n < 0) return;
    printf("stage-gnm: %s\n", line);
    if (g_klog >= 0) { write(g_klog, "stage-gnm: ", 11); write(g_klog, line, (size_t)n); write(g_klog, "\n", 1); }
}

/* CPU drawing */
static void fill_rect(uint32_t *fb, int x, int y, int w, int h, uint32_t colour) {
    int ix, iy;
    for (iy = y; iy < y + h; iy++) {
        if (iy < 0 || iy >= FRAME_HEIGHT) continue;
        for (ix = x; ix < x + w; ix++) {
            if (ix < 0 || ix >= FRAME_WIDTH) continue;
            fb[(size_t)iy * FRAME_WIDTH + ix] = colour;
        }
    }
}

static void draw_text(uint32_t *fb, int x, int y, const char *text, int scale, uint32_t colour) {
    const uint8_t *glyph;
    int row, col;
    for (; *text != '\0'; text++, x += 8 * scale) {
        unsigned char ch = (unsigned char)*text;
        if (ch > 127) ch = '?';
        glyph = font8x8_basic[ch];
        for (row = 0; row < 8; row++)
            for (col = 0; col < 8; col++)
                if (glyph[row] & (1u << col))
                    fill_rect(fb, x + col * scale, y + row * scale, scale, scale, colour);
    }
}

static void video_push_frame(int64_t frame_id) {
    OrbisKernelEvent ev;
    OrbisVideoOutFlipStatus status;
    int count = 0;
    if (g_video < 0 || !g_fb_ready) return;
    sceVideoOutSubmitFlip(g_video, g_active, ORBIS_VIDEO_OUT_FLIP_VSYNC, frame_id);
    for (;;) {
        if (sceVideoOutGetFlipStatus(g_video, &status) < 0) break;
        if (status.flipArg == frame_id) break;
        if (sceKernelWaitEqueue(g_flip_queue, &ev, 1, &count, NULL) != 0) break;
    }
    g_active = (g_active + 1) % FRAME_BUFFERS;
}

static int video_init(void) {
    OrbisVideoOutBufferAttribute attr;
    void *buffers[FRAME_BUFFERS];
    int32_t rc;
    int i;

    rc = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, NULL);
    g_video = rc;
    if (rc < 0) return rc;

    rc = sceKernelCreateEqueue(&g_flip_queue, "stage-gnm flip");
    if (rc < 0) return rc;
    sceVideoOutAddFlipEvent(g_flip_queue, g_video, NULL);

    g_direct_size = (size_t)FRAME_BYTES * FRAME_BUFFERS;
    g_direct_size = (g_direct_size + DIRECT_ALIGN - 1) / DIRECT_ALIGN * DIRECT_ALIGN;

    rc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), g_direct_size,
                                       DIRECT_ALIGN, 3, &g_direct_off);
    if (rc < 0) return rc;

    rc = sceKernelMapDirectMemory(&g_video_mem, g_direct_size, 0x33, 0,
                                  g_direct_off, DIRECT_ALIGN);
    if (rc < 0) { sceKernelReleaseDirectMemory(g_direct_off, g_direct_size); g_direct_size = 0; return rc; }

    for (i = 0; i < FRAME_BUFFERS; i++) {
        g_buffers[i] = (uint32_t *)((uint8_t *)g_video_mem + (size_t)i * FRAME_BYTES);
        buffers[i] = g_buffers[i];
    }

    sceVideoOutSetBufferAttribute(&attr, PIXEL_FORMAT, TILING_MODE, ASPECT_RATIO,
                                  FRAME_WIDTH, FRAME_HEIGHT, FRAME_WIDTH);
    rc = sceVideoOutRegisterBuffers(g_video, 0, buffers, FRAME_BUFFERS, &attr);
    if (rc < 0) return rc;

    sceVideoOutSetFlipRate(g_video, ORBIS_VIDEO_OUT_FLIP_60HZ);
    g_fb_ready = 1;
    return 0;
}

static void video_shutdown(void) {
    g_fb_ready = 0;
    if (g_video >= 0) { sceVideoOutUnregisterBuffers(g_video, 0); sceVideoOutClose(g_video); g_video = -1; }
    if (g_flip_queue != 0) { sceKernelDeleteEqueue(g_flip_queue); g_flip_queue = 0; }
    if (g_direct_size != 0) { sceKernelReleaseDirectMemory(g_direct_off, g_direct_size); g_direct_size = 0; g_video_mem = NULL; }
}

/* Checkpoints */
static const char *state_text(int state) {
    switch (state) {
    case CK_OK: return "OK  "; case CK_FAIL: return "FAIL"; case CK_RUNNING: return "...."; case CK_SKIP: return "SKIP"; default: return "    ";
    }
}
static uint32_t state_colour(int state) {
    switch (state) { case CK_OK: return COL_GOOD; case CK_FAIL: return COL_BAD; case CK_RUNNING: return COL_BUSY; default: return COL_DIM; }
}

static int ck_begin(const char *name) {
    Checkpoint *c;
    if (g_ck_count >= CK_MAX) return -1;
    c = &g_ck[g_ck_count];
    snprintf(c->name, sizeof(c->name), "%s", name);
    c->state = CK_RUNNING; c->rc = 0;
    snprintf(g_last_line, sizeof(g_last_line), "%s started", name);
    log_msg("%-40s started", name);
    return g_ck_count++;
}

static void ck_end(int index, int ok, int32_t rc) {
    if (index < 0 || index >= g_ck_count) return;
    g_ck[index].state = ok ? CK_OK : CK_FAIL;
    g_ck[index].rc = rc;
    snprintf(g_last_line, sizeof(g_last_line), "%s %s rc=0x%08X", g_ck[index].name, ok ? "OK" : "FAIL", (unsigned)rc);
    log_msg("%-40s %s rc=0x%08X", g_ck[index].name, ok ? "OK  " : "FAIL", (unsigned)rc);
}

static void screen_update(void) {
    if (!g_fb_ready || g_video < 0) return;
    uint32_t *fb = g_buffers[g_active];
    char line[192];
    int y = 150, i;
    memset(fb, 0, FRAME_BYTES);
    fill_rect(fb, 0, 0, FRAME_WIDTH, 96, COL_PANEL);
    fill_rect(fb, 0, 96, FRAME_WIDTH, 6, COL_ACCENT);
    draw_text(fb, 60, 24, APP_NAME "  Stage D checkpoints", 4, COL_TEXT);
    draw_text(fb, 60, 64, "build " APP_BUILD_DATE "   TITLE_ID KODI00004", 2, COL_DIM);
    for (i = 0; i < g_ck_count; i++) {
        snprintf(line, sizeof(line), "[%s] %-38s 0x%08X", state_text(g_ck[i].state), g_ck[i].name, (unsigned)g_ck[i].rc);
        draw_text(fb, 60, y, line, 2, state_colour(g_ck[i].state));
        y += 32;
    }
    if (i == 0) { draw_text(fb, 60, y, "[    ] waiting for the first checkpoint", 2, COL_DIM); y += 32; }
    y += 16;
    fill_rect(fb, 60, y, FRAME_WIDTH - 120, 3, COL_ACCENT); y += 24;
    snprintf(line, sizeof(line), "Last line: %s", g_last_line[0] ? g_last_line : "(none)");
    draw_text(fb, 60, y, line, 2, COL_TEXT); y += 40;
    fill_rect(fb, 0, FRAME_HEIGHT - 64, FRAME_WIDTH, 64, COL_PANEL);
    snprintf(line, sizeof(line), "Running. Screen %llu   CROSS: exit", (unsigned long long)g_flip_id);
    draw_text(fb, 60, FRAME_HEIGHT - 40, line, 2, COL_ACCENT);
    video_push_frame(g_flip_id++);
    g_screen_ready = 1;
}

/* Pad */
static int g_pad = -1;
static uint32_t g_buttons = 0, g_prev_buttons = 0;
static void pad_open(void) {
    OrbisUserServiceInitializeParams params;
    int32_t user_id = 0, rc;
    rc = scePadInit();
    if (rc != 0) { log_msg("scePadInit failed 0x%08X", (unsigned)rc); return; }
    params.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    sceUserServiceInitialize(&params);
    sceUserServiceGetInitialUser(&user_id);
    g_pad = scePadOpen(user_id, 0, 0, NULL);
    if (g_pad < 0) { log_msg("scePadOpen failed 0x%08X", (unsigned)g_pad); g_pad = -1; }
}
static void pad_poll(void) {
    OrbisPadData data;
    g_prev_buttons = g_buttons;
    if (g_pad < 0) return;
    memset(&data, 0, sizeof(data));
    if (scePadReadState(g_pad, &data) == 0) g_buttons = data.buttons;
}
static int pad_pressed(uint32_t b) { return (g_buttons & b) != 0 && (g_prev_buttons & b) == 0; }
static void pad_close(void) { if (g_pad >= 0) { scePadClose(g_pad); g_pad = -1; } }

/* Main */
int main(void) {
    log_open();
    int idx;

    idx = ck_begin("1. Application entry");
    ck_end(idx, 1, 0);

    /* 2. VideoOut initialization */
    idx = ck_begin("2. VideoOut initialization");
    int vrc = video_init();
    ck_end(idx, vrc == 0, vrc);
    screen_update();
    if (vrc != 0) {
        log_msg("VideoOut init failed; staying on CPU screen");
        /* keep screen visible */
        sleep(90);
        return 1;
    }

    pad_open();

    /* 3. GNM clear-utility init (no separate GNM init in reference) */
    MemoryAllocator garlicmem = memalloc_init(
        64 * 1024 * 1024,
        ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_RW |
            ORBIS_KERNEL_PROT_GPU_READ | ORBIS_KERNEL_PROT_GPU_WRITE,
        ORBIS_KERNEL_WC_GARLIC
    );
    idx = ck_begin("3. GNM clear-utility init");
    int cir = initclearutility(&garlicmem) ? 1 : 0;
    ck_end(idx, cir == 1, cir);
    screen_update();
    if (cir != 1) { sleep(90); video_shutdown(); return 1; }

    /* 4. GPU memory allocation: render target + cmd buffer + sync label */
    idx = ck_begin("4. GPU memory allocation");
    GnmRenderTarget fbtarget = {0};
    int mok = 1;
    int32_t mrc = 0;
    if (!initcolortarget(&fbtarget, &garlicmem, FRAME_WIDTH, FRAME_HEIGHT,
                         GNM_FMT_R8G8B8A8_SRGB, gnmGpuMode())) { mok = 0; mrc = -1; log_msg("initcolortarget failed"); }
    const size_t cmdmemsize = GNM_INDIRECT_BUFFER_MAX_BYTESIZE;
    void *cmdmem = NULL;
    if (mok) {
        cmdmem = memalloc_alloc(&garlicmem, cmdmemsize, GNM_ALIGNMENT_BUFFER_BYTES);
        if (!cmdmem) { mok = 0; mrc = -2; log_msg("cmd buffer alloc failed"); }
    }
    uint64_t *label = NULL;
    if (mok) {
        label = memalloc_alloc(&garlicmem, sizeof(uint64_t), sizeof(uint64_t));
        if (!label) { mok = 0; mrc = -3; log_msg("sync label alloc failed"); }
    }
    ck_end(idx, mok == 1, mrc);
    screen_update();
    if (mok != 1) { sleep(90); video_shutdown(); return 1; }

    /* displayctx-less: register render target later; setrts equivalent */
    /* We'll use the render target directly with raw VideoOut after success. */

    GnmCommandBuffer cmdbuf = gnmCmdInit(cmdmem, cmdmemsize, NULL, NULL);

    /* clear */
    const float clearcolor[4] = {0.06f, 0.08f, 0.12f, 1.0f};
    clearcolortarget(&cmdbuf, &fbtarget, clearcolor);
    gnmDrawCmdWaitGraphicsWrite(&cmdbuf, GNM_ACQUIRE_TARGET_CB0 | GNM_ACQUIRE_TARGET_DB);

    const GnmPrimitiveSetup primsetup = {
        .cullmode = GNM_CULL_NONE, .frontface = GNM_FACE_CCW,
        .frontmode = GNM_FILL_SOLID, .backmode = GNM_FILL_SOLID,
        .frontoffsetmode = false, .backoffsetmode = false,
        .vertexwindowoffsetenable = false, .provokemode = GNM_PROVOKINGVTX_FIRST,
        .perspectivecorrectiondisable = false,
    };
    gnmDrawCmdSetPrimitiveSetup(&cmdbuf, &primsetup);
    gnmDrawCmdSetRenderTarget(&cmdbuf, 0, &fbtarget);
    gnmDrawCmdSetRenderTargetMask(&cmdbuf, 0xf);
    setupviewport(&cmdbuf, 0, 0, FRAME_WIDTH, FRAME_HEIGHT, 0.5f, 0.5f);

    /* 5. Vertex shader loading */
    idx = ck_begin("5. Vertex shader loading");
    GnmVsShader *vshader = NULL;
    int vok = loadvshader(&vshader, &garlicmem, "/app0/assets/misc/tri.vert.sb");
    ck_end(idx, vok, vok ? 0 : -1);
    screen_update();
    if (!vok) { sleep(90); video_shutdown(); return 1; }

    /* 6. Fragment shader loading */
    idx = ck_begin("6. Fragment shader loading");
    GnmPsShader *pshader = NULL;
    int pok = loadpshader(&pshader, &garlicmem, "/app0/assets/misc/tri.frag.sb");
    ck_end(idx, pok, pok ? 0 : -1);
    screen_update();
    if (!pok) { sleep(90); video_shutdown(); return 1; }

    gnmDrawCmdSetVsShader(&cmdbuf, &vshader->registers, 0);
    gnmDrawCmdSetPsShader(&cmdbuf, &pshader->registers);
    gnmDrawCmdSetPsInputUsage(&cmdbuf, gnmVsShaderExportSemanticTable(vshader),
        vshader->numexportsemantics, gnmPsShaderInputSemanticTable(pshader),
        pshader->numinputsemantics);

    gnmDrawCmdSetPrimitiveType(&cmdbuf, GNM_PT_TRILIST);
    gnmDrawCmdDrawIndexAuto(&cmdbuf, 3);

    /* 7. Pipeline configuration */
    idx = ck_begin("7. Pipeline configuration");
    ck_end(idx, (vshader != NULL && pshader != NULL), 0);
    screen_update();

    /* 8. Command buffer initialization */
    idx = ck_begin("8. Command buffer initialization");
    ck_end(idx, cmdmem != NULL, 0);
    screen_update();

    gnmDrawCmdEventWriteEop(&cmdbuf, GNM_CACHE_FLUSH_TS, (uint64_t)label, GNM_DATA_SEL_SEND_DATA64, 1);

    const uint32_t *dcbaddr = cmdbuf.beginptr;
    uint32_t dcbsize = (cmdbuf.cmdptr - cmdbuf.beginptr) * sizeof(uint32_t);
    const uint32_t *ccbaddr = NULL;
    uint32_t ccbsize = 0;

    /* 9. GPU command submission */
    idx = ck_begin("9. GPU command submission");
    *label = 9;
    int32_t src = sceGnmSubmitCommandBuffers(1, (void *)&dcbaddr, &dcbsize, (void *)&ccbaddr, &ccbsize);
    ck_end(idx, src == 0, src);
    screen_update();
    if (src != 0) { sleep(90); video_shutdown(); return 1; }

    /* 10. GPU completion/synchronization (bounded) */
    idx = ck_begin("10. GPU completion/synchronization");
    uint64_t freq = sceKernelGetProcessTimeCounterFrequency();
    uint64_t start = sceKernelGetProcessTimeCounter();
    uint64_t timeout = (freq > 0) ? (freq * 5) : 0;
    int timedout = 0;
    if (freq == 0) {
        /* fallback: spin with a large iteration cap */
        unsigned long iters = 0;
        while (*label != 1 && iters < 1000000000UL) { iters++; }
        if (*label != 1) timedout = 1;
    } else {
        while (*label != 1) {
            if (sceKernelGetProcessTimeCounter() - start > timeout) { timedout = 1; break; }
        }
    }
    int syncok = (!timedout && *label == 1);
    ck_end(idx, syncok, timedout ? (int32_t)*label : 0);
    log_msg("sync: label=%llu timedout=%d", (unsigned long long)*label, timedout);
    screen_update();
    if (!syncok) { sleep(90); video_shutdown(); return 1; }

    /* register GNM render target on VideoOut and present */
    sceVideoOutUnregisterBuffers(g_video, 0);
    OrbisVideoOutBufferAttribute attr;
    void *rtaddr = gnmRtGetBaseAddr(&fbtarget);
    sceVideoOutSetBufferAttribute(&attr, PIXEL_FORMAT, TILING_MODE, ASPECT_RATIO,
                                  FRAME_WIDTH, FRAME_HEIGHT, gnmRtGetPitch(&fbtarget));
    int rrc = sceVideoOutRegisterBuffers(g_video, 0, &rtaddr, 1, &attr);
    log_msg("register GNM RT: %d", rrc);

    /* 11. Frame presentation */
    idx = ck_begin("11. Frame presentation");
    int frc = sceVideoOutSubmitFlip(g_video, 0, ORBIS_VIDEO_OUT_FLIP_VSYNC, g_flip_id);
    int flipok = (frc == 0);
    if (flipok) {
        OrbisKernelEvent ev; int count = 0;
        OrbisVideoOutFlipStatus st;
        for (;;) {
            if (sceVideoOutGetFlipStatus(g_video, &st) < 0) break;
            if (st.flipArg == g_flip_id) break;
            if (sceKernelWaitEqueue(g_flip_queue, &ev, 1, &count, NULL) != 0) break;
        }
    }
    int32_t sdone = sceGnmSubmitDone();
    ck_end(idx, flipok, flipok ? 0 : frc);
    log_msg("submitdone=%d", (int)sdone);
    screen_update();

    if (!flipok) { sleep(90); video_shutdown(); return 1; }

    /* Present frames for ~10 seconds */
    int frames = 0;
    for (frames = 0; frames < 300; frames++) {
        pad_poll();
        if (pad_pressed(ORBIS_PAD_BUTTON_CIRCLE) || pad_pressed(ORBIS_PAD_BUTTON_OPTIONS)) break;
        *label = 9;
        sceGnmSubmitCommandBuffers(1, (void *)&dcbaddr, &dcbsize, (void *)&ccbaddr, &ccbsize);
        uint64_t s = sceKernelGetProcessTimeCounter();
        uint64_t to = (freq > 0) ? (freq * 2) : 0;
        int toflag = 0;
        if (freq == 0) {
            unsigned long it = 0;
            while (*label != 1 && it < 100000000UL) it++;
            if (*label != 1) toflag = 1;
        } else {
            while (*label != 1) {
                if (sceKernelGetProcessTimeCounter() - s > to) { toflag = 1; break; }
            }
        }
        if (toflag) { log_msg("sync timeout in loop, label=%llu", (unsigned long long)*label); break; }
        sceVideoOutSubmitFlip(g_video, 0, ORBIS_VIDEO_OUT_FLIP_VSYNC, g_flip_id++);
        OrbisKernelEvent ev; int count = 0; OrbisVideoOutFlipStatus st;
        for (;;) {
            if (sceVideoOutGetFlipStatus(g_video, &st) < 0) break;
            if (st.flipArg == g_flip_id - 1) break;
            if (sceKernelWaitEqueue(g_flip_queue, &ev, 1, &count, NULL) != 0) break;
        }
        sceGnmSubmitDone();
        usleep(33000);
    }

    log_msg("Stage D complete: %d frames", frames);

    pad_close();
    video_shutdown();
    memalloc_destroy(&garlicmem);
    return 0;
}
