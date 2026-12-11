/*
 * KodiPS4 - Stage C: GPU render test, with checkpoints on the screen
 *
 * The program shows a CPU-drawn screen from the first moment that VideoOut
 * works. After every step it redraws and presents the screen again, so the
 * last visible line on the TV says where the program is. A step that fails,
 * hangs or crashes leaves that line on the screen instead of a black screen.
 *
 * The steps are:
 *
 *   1. application entry
 *   2. VideoOut open
 *   3. CPU framebuffer allocated, mapped and registered
 *   4. CPU screen presented
 *   5. controller open
 *   6. load libScePigletv2VSH
 *   7. scePigletSetConfigurationVSH
 *   8. eglGetDisplay
 *   9. eglInitialize, eglBindAPI, eglChooseConfig, surface, context, current
 *  10. GPU scene with OpenGL ES 2.0, then a full report screen
 *
 * This step compiles and links real GLSL ES 1.00 shaders with the runtime
 * compiler from libSceShaccVSH.sprx, then draws a coloured triangle with
 * glDrawArrays. Piglet and EGL setup are unchanged from Step 1.
 *
 * Written against the public OpenOrbis headers.
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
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

#define APP_NAME        "KodiPS4 GPU Test"
#define APP_VERSION     "0.4.0"
#define APP_BUILD_DATE  __DATE__ " " __TIME__

#ifndef APP_CONTENT_ID
#define APP_CONTENT_ID  "IV0000-KODI00003_00-KODIGPUTEST00001"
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

/* Colours for the CPU screens, A8B8G8R8 */
#define COL_BG          0xFF101820u
#define COL_PANEL       0xFF1C2630u
#define COL_TEXT        0xFFF0F0F0u
#define COL_DIM         0xFF8FA0B0u
#define COL_ACCENT      0xFF4FA3FFu
#define COL_GOOD        0xFF60D080u
#define COL_BAD         0xFFFF6060u
#define COL_BUSY        0xFFF0D040u

/* GPU scene length, and the report screen timeout */
#define SCENE_SECONDS   45
#define REPORT_SECONDS  90

/* ------------------------------------------------------------------ */
/* Kernel log                                                          */
/* ------------------------------------------------------------------ */

static int g_klog = -1;

static void log_open(void)
{
    g_klog = open("/dev/klog", O_WRONLY | O_APPEND);
    if (g_klog < 0)
        g_klog = -1;
}

/*
 * Every message goes to stdout (usable with a debugger) and to /dev/klog
 * (readable with GoldHEN or a klog server). The lines carry a fixed prefix
 * so they are easy to find: "stage-gpu:".
 */
static void log_msg(const char *fmt, ...)
{
    char line[320];
    va_list args;
    int n;

    va_start(args, fmt);
    n = vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);

    if (n < 0)
        return;

    printf("%s\n", line);

    if (g_klog >= 0) {
        write(g_klog, line, (size_t)n);
        write(g_klog, "\n", 1);
    }
}

/* ------------------------------------------------------------------ */
/* CPU drawing                                                         */
/* ------------------------------------------------------------------ */

static void fill_rect(uint32_t *fb, int x, int y, int w, int h, uint32_t colour)
{
    int ix, iy;

    for (iy = y; iy < y + h; iy++) {
        if (iy < 0 || iy >= FRAME_HEIGHT)
            continue;
        for (ix = x; ix < x + w; ix++) {
            if (ix < 0 || ix >= FRAME_WIDTH)
                continue;
            fb[(size_t)iy * FRAME_WIDTH + ix] = colour;
        }
    }
}

static void draw_text(uint32_t *fb, int x, int y, const char *text, int scale, uint32_t colour)
{
    const uint8_t *glyph;
    int row, col;

    for (; *text != '\0'; text++, x += 8 * scale) {
        unsigned char ch = (unsigned char)*text;

        if (ch > 127)
            ch = '?';

        glyph = font8x8_basic[ch];
        for (row = 0; row < 8; row++)
            for (col = 0; col < 8; col++)
                if (glyph[row] & (1u << col))
                    fill_rect(fb, x + col * scale, y + row * scale, scale, scale, colour);
    }
}

/* ------------------------------------------------------------------ */
/* VideoOut: the CPU screen                                            */
/* ------------------------------------------------------------------ */

static int          g_video = -1;
static OrbisKernelEqueue g_flip_queue = 0;
static void        *g_video_mem = NULL;
static off_t        g_direct_off = 0;
static size_t       g_direct_size = 0;
static uint32_t    *g_buffers[FRAME_BUFFERS] = { NULL, NULL };
static int          g_active = 0;
static int          g_fb_ready = 0;
static int64_t      g_flip_id = 0;

static void video_push_frame(int64_t frame_id)
{
    OrbisKernelEvent ev;
    OrbisVideoOutFlipStatus status;
    int count = 0;

    if (g_video < 0 || !g_fb_ready)
        return;

    sceVideoOutSubmitFlip(g_video, g_active, ORBIS_VIDEO_OUT_FLIP_VSYNC, frame_id);

    for (;;) {
        if (sceVideoOutGetFlipStatus(g_video, &status) < 0)
            break;
        if (status.flipArg == frame_id)
            break;
        if (sceKernelWaitEqueue(g_flip_queue, &ev, 1, &count, NULL) != 0)
            break;
    }

    g_active = (g_active + 1) % FRAME_BUFFERS;
}

/* ------------------------------------------------------------------ */
/* Checkpoint log                                                      */
/* ------------------------------------------------------------------ */

#define CK_MAX   40

#define CK_PENDING  0
#define CK_RUNNING  1
#define CK_OK       2
#define CK_FAIL     3
#define CK_SKIP     4

typedef struct {
    char    name[40];
    int     state;
    int32_t rc;
} Checkpoint;

/* One result per directory tried for the matched Piglet + Shacc pair. */
#define MOD_ATTEMPTS_MAX 8

typedef struct {
    char     dir[128];
    char     piglet_path[256];
    int32_t  piglet_rc;
    int      piglet_loaded;
    char     shacc_path[256];
    int32_t  shacc_rc;
    int      shacc_loaded;
    int      piglet_unloaded;
    int      pair_ok;
} ModuleAttempt;

static Checkpoint g_ck[CK_MAX];
static ModuleAttempt g_mod[MOD_ATTEMPTS_MAX];
static int           g_mod_count = 0;
static int        g_ck_count;
static int        g_screen_ready = 0;
static char       g_last_line[96] = "";

static char       g_gl_version[96] = "";
static char       g_gl_vendor[96] = "";
static char       g_gl_renderer[96] = "";

/*
 * The four values of the eglGetDisplay step, kept apart on purpose. A handle
 * (an address) and an error code (a small number) are different things and
 * must never be printed as one value.
 */
static int32_t    g_egl_arg = 0;
static uintptr_t  g_egl_return = 0;
static uintptr_t  g_egl_no_display = 0;
static int32_t    g_egl_error_before = 0;
static int32_t    g_egl_error = 0;
static int        g_egl_checked = 0;
static int        g_egl_fail = 0;

static const char *egl_error_name(int32_t error)
{
    switch (error) {
    case 0x3000: return "EGL_SUCCESS (no error was set)";
    case 0x3001: return "EGL_NOT_INITIALIZED";
    case 0x3002: return "EGL_BAD_ACCESS";
    case 0x3003: return "EGL_BAD_ALLOC";
    case 0x3004: return "EGL_BAD_ATTRIBUTE";
    case 0x3005: return "EGL_BAD_CONFIG";
    case 0x3006: return "EGL_BAD_CONTEXT";
    case 0x3007: return "EGL_BAD_CURRENT_SURFACE";
    case 0x3008: return "EGL_BAD_DISPLAY";
    case 0x3009: return "EGL_BAD_MATCH";
    case 0x300A: return "EGL_BAD_NATIVE_PIXMAP";
    case 0x300B: return "EGL_BAD_NATIVE_WINDOW";
    case 0x300C: return "EGL_BAD_PARAMETER";
    case 0x300D: return "EGL_BAD_SURFACE";
    default:     return "unknown EGL error";
    }
}

/*
 * Memory diagnostics.
 *
 * The OpenOrbis prototypes of the two "available memory" functions declare
 * the out parameters by value:
 *
 *   orbis/libkernel.h:53  int32_t sceKernelAvailableDirectMemorySize(off_t, off_t, size_t, off_t, size_t);
 *   orbis/libkernel.h:55  int32_t sceKernelAvailableFlexibleMemorySize(size_t);
 *
 * The real functions take pointers, so the calls below cast the address to the
 * correct signature. The same casts are used by the reference port (Ship of
 * Harkinian, Ps4Platform.cpp, LogMemory()).
 *
 * sceKernelAvailableDirectMemorySize reports the largest free block in the
 * given address range, not the sum of all free blocks. The log says so.
 * These calls allocate nothing.
 */
typedef int32_t (*AvailableDirectMemoryFn)(off_t, off_t, size_t, off_t *, size_t *);
typedef int32_t (*AvailableFlexibleMemoryFn)(size_t *);

#define MIB(bytes)   ((unsigned)((size_t)(bytes) / (1024u * 1024u)))

static size_t largest_free_direct_block(void)
{
    off_t  physical_address = 0;
    size_t block_size = 0;

    ((AvailableDirectMemoryFn)(void *)sceKernelAvailableDirectMemorySize)(
        0, (off_t)sceKernelGetDirectMemorySize(), 0, &physical_address, &block_size);

    return block_size;
}

static size_t free_flexible_memory(void)
{
    size_t flexible = 0;

    ((AvailableFlexibleMemoryFn)(void *)sceKernelAvailableFlexibleMemorySize)(&flexible);

    return flexible;
}

static void log_memory(const char *when)
{
    size_t total = sceKernelGetDirectMemorySize();
    size_t block = largest_free_direct_block();
    size_t flexible = free_flexible_memory();

    log_msg("stage-gpu: memory %s: direct total %u MiB, largest free direct block %u MiB, "
            "free flexible %u MiB (1 MiB = 1048576 bytes)",
            when, MIB(total), MIB(block), MIB(flexible));
}

/* One Piglet memory configuration, as used by the reference port. */
typedef struct {
    uint32_t system_mb;       /* system shared memory         */
    uint32_t video_mb;        /* video shared memory          */
    uint32_t flexible_mb;     /* max mapped flexible memory   */
    uint32_t draw_mb;         /* draw command buffer          */
    uint32_t lcue_mb;         /* lcue resource buffer         */
    uint32_t need_direct_mb;  /* largest free direct block needed, 0 = no check */
} PigletCandidate;

#define PGL_CANDIDATES   6

/* One result per candidate, for the screen and the log. */
#define ATTEMPT_NOT_TRIED       0
#define ATTEMPT_SKIPPED         1
#define ATTEMPT_CONFIG_REJECTED 2
#define ATTEMPT_DISPLAY_FAILED  3
#define ATTEMPT_OK              4

typedef struct {
    uint32_t system_mb;
    uint32_t video_mb;
    uint32_t flexible_mb;
    uint32_t draw_mb;
    uint32_t lcue_mb;
    uint32_t free_direct_mb;
    int      state;
    int32_t  config_rc;
    int32_t  egl_error;
} PigletAttempt;

static PigletAttempt g_attempt[PGL_CANDIDATES];
static int           g_attempt_count = 0;
static int           g_pgl_all_failed = 0;

static uint64_t   g_scene_frames = 0;
static double     g_scene_seconds = 0.0;
static double     g_scene_fps = 0.0;
static int        g_scene_done = 0;

static void screen_update(void);

static int ck_begin(const char *name)
{
    Checkpoint *c;

    if (g_ck_count >= CK_MAX)
        return -1;

    c = &g_ck[g_ck_count];
    snprintf(c->name, sizeof(c->name), "%s", name);
    c->state = CK_RUNNING;
    c->rc = 0;

    snprintf(g_last_line, sizeof(g_last_line), "%s started", name);
    screen_update();

    return g_ck_count++;
}

static void ck_end(int index, int ok, int32_t rc)
{
    if (index < 0 || index >= g_ck_count)
        return;

    g_ck[index].state = ok ? CK_OK : CK_FAIL;
    g_ck[index].rc = rc;

    snprintf(g_last_line, sizeof(g_last_line), "%s %s rc=0x%08X",
             g_ck[index].name, ok ? "OK" : "FAIL", (unsigned)rc);
    log_msg("stage-gpu: %-30s %s  rc=0x%08X",
            g_ck[index].name, ok ? "OK  " : "FAIL", (unsigned)rc);

    screen_update();
}

static void ck_skip(int index, int32_t rc)
{
    if (index < 0 || index >= g_ck_count)
        return;

    g_ck[index].state = CK_SKIP;
    g_ck[index].rc = rc;

    snprintf(g_last_line, sizeof(g_last_line), "%s SKIP rc=0x%08X",
             g_ck[index].name, (unsigned)rc);
    log_msg("stage-gpu: %-30s SKIP rc=0x%08X",
            g_ck[index].name, (unsigned)rc);

    screen_update();
}

/* ------------------------------------------------------------------ */
/* Checkpoint screen                                                   */
/* ------------------------------------------------------------------ */

static const char *state_text(int state)
{
    switch (state) {
    case CK_OK:      return "OK  ";
    case CK_FAIL:    return "FAIL";
    case CK_RUNNING: return "....";
    case CK_SKIP:    return "SKIP";
    default:         return "    ";
    }
}

static uint32_t state_colour(int state)
{
    switch (state) {
    case CK_OK:      return COL_GOOD;
    case CK_FAIL:    return COL_BAD;
    case CK_RUNNING: return COL_BUSY;
    case CK_SKIP:    return COL_DIM;
    default:         return COL_DIM;
    }
}

static void draw_checkpoints(uint32_t *fb, uint64_t frame, int final)
{
    char line[192];
    int y = 150;
    int i;

    memset(fb, 0, FRAME_BYTES);

    fill_rect(fb, 0, 0, FRAME_WIDTH, 96, COL_PANEL);
    fill_rect(fb, 0, 96, FRAME_WIDTH, 6, COL_ACCENT);

    draw_text(fb, 60, 24, APP_NAME "  Stage C checkpoints", 4, COL_TEXT);
    draw_text(fb, 60, 64, "build " APP_BUILD_DATE "   TITLE_ID KODI00003", 2, COL_DIM);

    for (i = 0; i < g_ck_count; i++) {
        snprintf(line, sizeof(line), "[%s] %-34s 0x%08X",
                 state_text(g_ck[i].state), g_ck[i].name, (unsigned)g_ck[i].rc);
        draw_text(fb, 60, y, line, 2, state_colour(g_ck[i].state));
        y += 32;
    }

    if (i == 0) {
        draw_text(fb, 60, y, "[    ] waiting for the first checkpoint", 2, COL_DIM);
        y += 32;
    }

    y += 16;
    fill_rect(fb, 60, y, FRAME_WIDTH - 120, 3, COL_ACCENT);
    y += 24;

    snprintf(line, sizeof(line), "Last line: %s",
             g_last_line[0] ? g_last_line : "(none)");
    draw_text(fb, 60, y, line, 2, COL_TEXT);
    y += 40;

    if (g_egl_checked) {
        snprintf(line, sizeof(line), "[1] native display argument : %d (0x%08X)",
                 (int)g_egl_arg, (unsigned)g_egl_arg);
        draw_text(fb, 60, y, line, 2, COL_TEXT);
        y += 28;

        snprintf(line, sizeof(line), "[2] eglGetDisplay returned : 0x%016llX",
                 (unsigned long long)g_egl_return);
        draw_text(fb, 60, y, line, 2, COL_TEXT);
        y += 28;

        snprintf(line, sizeof(line), "[3] EGL_NO_DISPLAY          : 0x%016llX",
                 (unsigned long long)g_egl_no_display);
        draw_text(fb, 60, y, line, 2, COL_TEXT);
        y += 28;

        snprintf(line, sizeof(line), "[4] eglGetError now         : 0x%04X %s",
                 (unsigned)g_egl_error, egl_error_name(g_egl_error));
        draw_text(fb, 60, y, line, 2, g_egl_fail ? COL_BAD : COL_GOOD);
        y += 32;

        if (g_egl_fail && g_egl_error == 0x3000) {
            draw_text(fb, 60, y, "EGL_SUCCESS is not a failure code: the call set no EGL error.",
                      2, COL_BUSY);
            y += 28;
        }
    }

    /* One line per Piglet memory candidate: the values, the result and the
     * largest free direct block seen before the attempt. */
    for (i = 0; i < g_attempt_count && !final; i++) {
        const char *result;
        uint32_t   colour;

        switch (g_attempt[i].state) {
        case ATTEMPT_SKIPPED:         result = "SKIPPED";        colour = COL_DIM;  break;
        case ATTEMPT_CONFIG_REJECTED: result = "CONFIG REFUSED"; colour = COL_BAD;  break;
        case ATTEMPT_DISPLAY_FAILED:  result = "EGL NO DISPLAY"; colour = COL_BAD;  break;
        case ATTEMPT_OK:              result = "EGL DISPLAY OK"; colour = COL_GOOD; break;
        default:                      result = "not tried";      colour = COL_DIM;  break;
        }

        snprintf(line, sizeof(line), "C%d %u/%u/%u +%u/%u MiB  %-15s  egl=0x%04X  free=%u MiB",
                 i + 1,
                 (unsigned)g_attempt[i].system_mb, (unsigned)g_attempt[i].video_mb,
                 (unsigned)g_attempt[i].flexible_mb, (unsigned)g_attempt[i].draw_mb,
                 (unsigned)g_attempt[i].lcue_mb, result,
                 (unsigned)g_attempt[i].egl_error,
                 (unsigned)g_attempt[i].free_direct_mb);
        draw_text(fb, 60, y, line, 2, colour);
        y += 28;
    }

    if (g_pgl_all_failed && !final) {
        draw_text(fb, 60, y, "All 6 Piglet configurations failed. Read the [PIG] lines in /dev/klog.",
                  2, COL_BAD);
        y += 28;
    }

    /* Module loading attempts: show every directory, path and loader result. */
    if (g_mod_count > 0) {
        y += 8;
        draw_text(fb, 60, y, "Module loading attempts (Piglet + Shacc matched pair):", 2, COL_ACCENT);
        y += 28;
        for (i = 0; i < g_mod_count; i++) {
            const ModuleAttempt *ma = &g_mod[i];

            snprintf(line, sizeof(line), "D%d %s", i + 1, ma->dir);
            draw_text(fb, 60, y, line, 2, ma->pair_ok ? COL_GOOD : COL_BAD);
            y += 24;

            snprintf(line, sizeof(line), "  Piglet: %s", ma->piglet_path);
            draw_text(fb, 60, y, line, 2, ma->piglet_loaded ? COL_GOOD : COL_BAD);
            y += 24;
            snprintf(line, sizeof(line), "     rc=0x%08X (%d)  loaded=%s",
                     (unsigned)ma->piglet_rc, (int)ma->piglet_rc,
                     ma->piglet_loaded ? "yes" : "no");
            draw_text(fb, 60, y, line, 2, ma->piglet_loaded ? COL_GOOD : COL_BAD);
            y += 24;

            snprintf(line, sizeof(line), "  Shacc:  %s", ma->shacc_path);
            draw_text(fb, 60, y, line, 2,
                      ma->shacc_loaded ? COL_GOOD : (ma->piglet_loaded ? COL_BAD : COL_DIM));
            y += 24;
            if (ma->piglet_loaded) {
                snprintf(line, sizeof(line), "     rc=0x%08X (%d)  loaded=%s  unloaded=%s  pair=%s",
                         (unsigned)ma->shacc_rc, (int)ma->shacc_rc,
                         ma->shacc_loaded ? "yes" : "no",
                         ma->piglet_unloaded ? "yes" : "no",
                         ma->pair_ok ? "yes" : "no");
            } else {
                snprintf(line, sizeof(line), "     rc=not attempted (Piglet failed)  pair=no");
            }
            draw_text(fb, 60, y, line, 2,
                      ma->pair_ok ? COL_GOOD : COL_BAD);
            y += 28;
        }
    }

    if (final) {
        snprintf(line, sizeof(line), "GPU frames presented: %llu, %.1f s, %.1f FPS, done=%d",
                 (unsigned long long)g_scene_frames, g_scene_seconds, g_scene_fps,
                 g_scene_done);
        draw_text(fb, 60, y, line, 2, COL_TEXT);
        y += 32;

        snprintf(line, sizeof(line), "GL_VERSION:  %s", g_gl_version[0] ? g_gl_version : "none");
        draw_text(fb, 60, y, line, 2, COL_TEXT);
        y += 32;

        snprintf(line, sizeof(line), "GL_RENDERER: %s", g_gl_renderer[0] ? g_gl_renderer : "none");
        draw_text(fb, 60, y, line, 2, COL_TEXT);
        y += 32;

        snprintf(line, sizeof(line), "Content ID:  %s", APP_CONTENT_ID);
        draw_text(fb, 60, y, line, 2, COL_DIM);
        y += 32;
    }

    fill_rect(fb, 0, FRAME_HEIGHT - 64, FRAME_WIDTH, 64, COL_PANEL);

    if (final) {
        snprintf(line, sizeof(line), "Report frame %llu   CROSS: exit to the PS4 menu",
                 (unsigned long long)frame);
    } else {
        snprintf(line, sizeof(line), "Running. Screen %llu   CROSS: exit",
                 (unsigned long long)frame);
    }

    draw_text(fb, 60, FRAME_HEIGHT - 40, line, 2, COL_ACCENT);
}

/*
 * Redraw and present the checkpoint screen. This is the heart of the
 * diagnostic build: the screen is never left stale, and a step that hangs
 * leaves its "...." line and the "Last line" text on the TV.
 */
static void screen_update(void)
{
    if (!g_fb_ready || g_video < 0)
        return;

    draw_checkpoints(g_buffers[g_active], (uint64_t)g_flip_id, 0);
    video_push_frame(g_flip_id++);
    g_screen_ready = 1;
}

/* ------------------------------------------------------------------ */
/* VideoOut setup                                                      */
/* ------------------------------------------------------------------ */

static int video_init(void)
{
    OrbisVideoOutBufferAttribute attr;
    void *buffers[FRAME_BUFFERS];
    int32_t rc;
    int index;
    int i;

    index = ck_begin("VideoOut open");
    rc = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, NULL);
    g_video = rc;

    if (rc < 0) {
        ck_end(index, 0, rc);
        log_msg("stage-gpu: sceVideoOutOpen failed: 0x%08X", (unsigned)rc);
        return -1;
    }
    ck_end(index, 1, rc);

    index = ck_begin("VideoOut flip queue");
    rc = sceKernelCreateEqueue(&g_flip_queue, "kodi-ps4-gpu flip");
    if (rc < 0) {
        ck_end(index, 0, rc);
        return -1;
    }
    sceVideoOutAddFlipEvent(g_flip_queue, g_video, NULL);
    ck_end(index, 1, rc);

    index = ck_begin("CPU framebuffer memory");

    g_direct_size = (size_t)FRAME_BYTES * FRAME_BUFFERS;
    g_direct_size = (g_direct_size + DIRECT_ALIGN - 1) / DIRECT_ALIGN * DIRECT_ALIGN;

    rc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), g_direct_size,
                                       DIRECT_ALIGN, 3, &g_direct_off);
    if (rc < 0) {
        ck_end(index, 0, rc);
        return -1;
    }

    rc = sceKernelMapDirectMemory(&g_video_mem, g_direct_size, 0x33, 0,
                                  g_direct_off, DIRECT_ALIGN);
    if (rc < 0) {
        ck_end(index, 0, rc);
        sceKernelReleaseDirectMemory(g_direct_off, g_direct_size);
        g_direct_size = 0;
        return -1;
    }

    for (i = 0; i < FRAME_BUFFERS; i++) {
        g_buffers[i] = (uint32_t *)((uint8_t *)g_video_mem + (size_t)i * FRAME_BYTES);
        buffers[i] = g_buffers[i];
    }

    ck_end(index, 1, 0);

    index = ck_begin("CPU framebuffer register");

    sceVideoOutSetBufferAttribute(&attr, PIXEL_FORMAT, TILING_MODE, ASPECT_RATIO,
                                  FRAME_WIDTH, FRAME_HEIGHT, FRAME_WIDTH);

    rc = sceVideoOutRegisterBuffers(g_video, 0, buffers, FRAME_BUFFERS, &attr);
    if (rc < 0) {
        ck_end(index, 0, rc);
        return -1;
    }

    sceVideoOutSetFlipRate(g_video, ORBIS_VIDEO_OUT_FLIP_60HZ);
    g_fb_ready = 1;
    ck_end(index, 1, rc);

    index = ck_begin("CPU screen presented");
    ck_end(index, 1, 0);   /* ck_end calls screen_update, so a frame goes out */

    return 0;
}

static void video_shutdown(void)
{
    g_fb_ready = 0;

    if (g_video >= 0) {
        sceVideoOutUnregisterBuffers(g_video, 0);
        sceVideoOutClose(g_video);
        g_video = -1;
    }

    if (g_flip_queue != 0) {
        sceKernelDeleteEqueue(g_flip_queue);
        g_flip_queue = 0;
    }

    if (g_direct_size != 0) {
        sceKernelReleaseDirectMemory(g_direct_off, g_direct_size);
        g_direct_size = 0;
        g_video_mem = NULL;
    }
}

/* ------------------------------------------------------------------ */
/* Console input                                                       */
/* ------------------------------------------------------------------ */

static int          g_pad = -1;
static uint32_t     g_buttons = 0;
static uint32_t     g_prev_buttons = 0;

static void pad_open(void)
{
    OrbisUserServiceInitializeParams params;
    int32_t user_id = 0;
    int32_t rc;
    int index;

    index = ck_begin("Controller open");

    rc = scePadInit();
    if (rc != 0) {
        ck_end(index, 0, rc);
        return;
    }

    params.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    if (sceUserServiceInitialize(&params) != 0)
        log_msg("stage-gpu: sceUserServiceInitialize failed");

    if (sceUserServiceGetInitialUser(&user_id) != 0)
        user_id = 0;

    g_pad = scePadOpen(user_id, 0, 0, NULL);
    if (g_pad < 0) {
        log_msg("stage-gpu: scePadOpen failed: 0x%08X", (unsigned)g_pad);
        ck_end(index, 0, g_pad);
        g_pad = -1;
        return;
    }

    ck_end(index, 1, g_pad);
}

static void pad_poll(void)
{
    OrbisPadData data;

    g_prev_buttons = g_buttons;

    if (g_pad < 0)
        return;

    memset(&data, 0, sizeof(data));
    if (scePadReadState(g_pad, &data) != 0)
        g_buttons = data.buttons;
}

static int pad_pressed(uint32_t button)
{
    return (g_buttons & button) != 0 && (g_prev_buttons & button) == 0;
}

static void pad_close(void)
{
    if (g_pad >= 0) {
        scePadClose(g_pad);
        g_pad = -1;
    }
}

/* ------------------------------------------------------------------ */
/* GPU state                                                           */
/* ------------------------------------------------------------------ */

static int32_t       g_piglet = -1;
static int32_t       g_shacc = -1;
static int32_t       g_module_load_rc = 0;

static GLuint        g_vs = 0;
static GLuint        g_fs = 0;
static GLuint        g_program = 0;
static GLint         g_attr_pos = -1;
static GLint         g_attr_color = -1;
static int           g_shaders_ready = 0;
static int           g_first_frame = 1;
static GLenum        g_triangle_setup_error = GL_NO_ERROR;
static GLenum        g_triangle_draw_error = GL_NO_ERROR;
static int           g_triangle_drawn = 0;

static EGLDisplay    g_display = EGL_NO_DISPLAY;
static EGLSurface    g_surface = EGL_NO_SURFACE;
static EGLContext    g_context = EGL_NO_CONTEXT;

static OrbisPglWindow g_window = { 0, 0, 0, 0 };
static OrbisPglConfig g_config;

static int           g_gpu_ready = 0;
static uint32_t      g_clear_calls = 0;

/* ------------------------------------------------------------------ */
/* GPU drawing: clear + scissor rectangles, no shader                   */
/* ------------------------------------------------------------------ */

static void gl_check(const char *where)
{
    GLenum err = glGetError();

    if (err != GL_NO_ERROR)
        log_msg("stage-gpu: %s -> GL error 0x%04X", where, (unsigned)err);
}

static void gpu_set_color(uint32_t rgb)
{
    glClearColor((float)((rgb >> 16) & 0xFF) / 255.0f,
                 (float)((rgb >> 8) & 0xFF) / 255.0f,
                 (float)(rgb & 0xFF) / 255.0f,
                 1.0f);
}

static void gpu_clear_all(uint32_t rgb)
{
    glDisable(GL_SCISSOR_TEST);
    gpu_set_color(rgb);
    glClear(GL_COLOR_BUFFER_BIT);
    g_clear_calls++;
}

/* A rectangle in pixels, origin at the top left as on the screen. */
static void gpu_rect(float x, float y, float w, float h, uint32_t rgb)
{
    int ix = (int)x;
    int iy = (int)y;
    int iw = (int)w;
    int ih = (int)h;

    if (iw <= 0 || ih <= 0)
        return;
    if (ix < 0) {
        iw += ix;
        ix = 0;
    }
    if (iy < 0) {
        ih += iy;
        iy = 0;
    }
    if (ix + iw > FRAME_WIDTH)
        iw = FRAME_WIDTH - ix;
    if (iy + ih > FRAME_HEIGHT)
        ih = FRAME_HEIGHT - iy;
    if (iw <= 0 || ih <= 0)
        return;

    if (!glIsEnabled(GL_SCISSOR_TEST))
        glEnable(GL_SCISSOR_TEST);

    /* OpenGL puts the scissor origin at the bottom left. */
    glScissor(ix, FRAME_HEIGHT - (iy + ih), iw, ih);
    gpu_set_color(rgb);
    glClear(GL_COLOR_BUFFER_BIT);
    g_clear_calls++;
}

/*
 * Text on the GPU without a shader: every run of glyph pixels becomes one
 * scissored clear. A character uses a few small clears, so a screen of text
 * stays cheap.
 */
static void gpu_text(float x, float y, const char *text, float scale, uint32_t rgb)
{
    for (; *text != '\0'; text++, x += 8.0f * scale) {
        unsigned char ch = (unsigned char)*text;
        const uint8_t *glyph;
        int row;

        if (ch > 127)
            ch = '?';

        glyph = font8x8_basic[ch];

        for (row = 0; row < 8; row++) {
            uint8_t bits = glyph[row];
            int col = 0;

            while (col < 8) {
                int start;

                if ((bits & (1u << col)) == 0) {
                    col++;
                    continue;
                }

                start = col;
                while (col < 8 && (bits & (1u << col)) != 0)
                    col++;

                gpu_rect(x + (float)start * scale, y + (float)row * scale,
                         (float)(col - start) * scale, scale, rgb);
            }
        }
    }
}

static void gpu_render_frame(uint64_t frame, double seconds, double fps)
{
    char line[160];

    static const GLfloat verts[] = {
        /* x,     y,     r,   g,   b  */
         0.0f,  0.6f,  1.0f, 0.0f, 0.0f,
        -0.6f, -0.6f,  0.0f, 1.0f, 0.0f,
         0.6f, -0.6f,  0.0f, 0.0f, 1.0f,
    };

    (void)seconds;

    glViewport(0, 0, FRAME_WIDTH, FRAME_HEIGHT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    /* Dark background */
    glClearColor(0.06f, 0.08f, 0.12f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    /* One large centered triangle, three vertex colours interpolated. */
    g_triangle_drawn = 0;
    g_triangle_setup_error = GL_NO_ERROR;
    g_triangle_draw_error = GL_NO_ERROR;
    if (g_shaders_ready && g_program != 0) {
        GLenum pre_err;
        /* Drain and log any GL error already pending before this draw. */
        while ((pre_err = glGetError()) != GL_NO_ERROR) {
            log_msg("stage-gpu: pre-existing GL error before draw: 0x%04X", (unsigned)pre_err);
        }

        glUseProgram(g_program);
        glVertexAttribPointer((GLuint)g_attr_pos, 2, GL_FLOAT, GL_FALSE,
                              5 * (GLsizei)sizeof(GLfloat), verts);
        glEnableVertexAttribArray((GLuint)g_attr_pos);
        glVertexAttribPointer((GLuint)g_attr_color, 3, GL_FLOAT, GL_FALSE,
                              5 * (GLsizei)sizeof(GLfloat), verts + 2);
        glEnableVertexAttribArray((GLuint)g_attr_color);

        /* Check setup before issuing the draw call. */
        g_triangle_setup_error = glGetError();
        if (g_triangle_setup_error != GL_NO_ERROR) {
            log_msg("stage-gpu: GL error after program/attribute setup: 0x%04X",
                    (unsigned)g_triangle_setup_error);
        }

        glDrawArrays(GL_TRIANGLES, 0, 3);
        /* Check the draw submission now, before any later clear changes GL state. */
        g_triangle_draw_error = glGetError();
        g_triangle_drawn = 1;
        if (g_triangle_draw_error != GL_NO_ERROR) {
            log_msg("stage-gpu: GL error after glDrawArrays: 0x%04X",
                    (unsigned)g_triangle_draw_error);
        }
        glDisableVertexAttribArray((GLuint)g_attr_pos);
        glDisableVertexAttribArray((GLuint)g_attr_color);
        glUseProgram(0);
    }

    /* Status text via scissored clears (outside the triangle). */
    gpu_text(70.0f, 40.0f, "KodiPS4 GPU Test - GLES2 triangle", 4.0f, 0xF0F0F0u);
    gpu_text(70.0f, 90.0f, "Renderer: OpenGL ES 2.0 on the PS4 GPU", 2.0f, 0x8FA0B0u);

    snprintf(line, sizeof(line), "GL_VERSION:  %s", g_gl_version);
    gpu_text(70.0f, 960.0f, line, 2.0f, 0xF0F0F0u);

    snprintf(line, sizeof(line), "GL_RENDERER: %s", g_gl_renderer);
    gpu_text(70.0f, 990.0f, line, 2.0f, 0xF0F0F0u);

    snprintf(line, sizeof(line), "Frame %llu   FPS %.1f",
             (unsigned long long)frame, fps);
    gpu_text(70.0f, 1020.0f, line, 2.0f, 0x8FA0B0u);

    gpu_text(70.0f, 1055.0f, "CROSS: exit to the PS4 menu", 2.0f, 0x8FA0B0u);

    gl_check("render frame");
}

/* Helpers to read OpenGL info logs into /dev/klog. */
static void log_shader_info_log(GLuint shader, const char *label)
{
    GLint length = 0;

    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    if (length > 1) {
        char buf[1024];
        if (length > (GLint)sizeof(buf) - 1)
            length = (GLint)sizeof(buf) - 1;
        glGetShaderInfoLog(shader, length, NULL, buf);
        buf[length] = '\0';
        log_msg("stage-gpu: %s info log: %s", label, buf);
    }
}

static void log_program_info_log(GLuint program, const char *label)
{
    GLint length = 0;

    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
    if (length > 1) {
        char buf[1024];
        if (length > (GLint)sizeof(buf) - 1)
            length = (GLint)sizeof(buf) - 1;
        glGetProgramInfoLog(program, length, NULL, buf);
        buf[length] = '\0';
        log_msg("stage-gpu: %s info log: %s", label, buf);
    }
}

static int gpu_compile_shaders(void)
{
    static const char *vs_src =
        "attribute vec2 a_pos;\n"
        "attribute vec3 a_color;\n"
        "varying vec3 v_color;\n"
        "void main() {\n"
        "    gl_Position = vec4(a_pos, 0.0, 1.0);\n"
        "    v_color = a_color;\n"
        "}\n";
    static const char *fs_src =
        "precision mediump float;\n"
        "varying vec3 v_color;\n"
        "void main() {\n"
        "    gl_FragColor = vec4(v_color, 1.0);\n"
        "}\n";
    int idx;
    GLint status = 0;

    /* 3. Vertex shader creation */
    idx = ck_begin("Vertex shader create");
    g_vs = glCreateShader(GL_VERTEX_SHADER);
    ck_end(idx, g_vs != 0, (int32_t)g_vs);
    if (g_vs == 0) {
        log_msg("stage-gpu: glCreateShader vertex failed");
        return 0;
    }

    /* 4. Vertex shader compilation */
    idx = ck_begin("Vertex shader compile");
    glShaderSource(g_vs, 1, &vs_src, NULL);
    glCompileShader(g_vs);
    ck_end(idx, 1, 0);
    gl_check("glCompileShader vertex");

    /* 5. Vertex shader compile status */
    idx = ck_begin("Vertex shader status");
    glGetShaderiv(g_vs, GL_COMPILE_STATUS, &status);
    if (status != GL_TRUE) {
        log_shader_info_log(g_vs, "vertex shader");
        ck_end(idx, 0, (int32_t)status);
        log_msg("stage-gpu: vertex shader compile FAILED status=%d", (int)status);
        return 0;
    }
    ck_end(idx, 1, (int32_t)status);
    log_msg("stage-gpu: vertex shader compiled OK");

    /* 6. Fragment shader creation */
    idx = ck_begin("Fragment shader create");
    g_fs = glCreateShader(GL_FRAGMENT_SHADER);
    ck_end(idx, g_fs != 0, (int32_t)g_fs);
    if (g_fs == 0) {
        log_msg("stage-gpu: glCreateShader fragment failed");
        return 0;
    }

    /* 7. Fragment shader compilation */
    idx = ck_begin("Fragment shader compile");
    glShaderSource(g_fs, 1, &fs_src, NULL);
    glCompileShader(g_fs);
    ck_end(idx, 1, 0);
    gl_check("glCompileShader fragment");

    /* 8. Fragment shader compile status */
    idx = ck_begin("Fragment shader status");
    status = 0;
    glGetShaderiv(g_fs, GL_COMPILE_STATUS, &status);
    if (status != GL_TRUE) {
        log_shader_info_log(g_fs, "fragment shader");
        ck_end(idx, 0, (int32_t)status);
        log_msg("stage-gpu: fragment shader compile FAILED status=%d", (int)status);
        return 0;
    }
    ck_end(idx, 1, (int32_t)status);
    log_msg("stage-gpu: fragment shader compiled OK");

    /* 9. Program creation */
    idx = ck_begin("Program create");
    g_program = glCreateProgram();
    ck_end(idx, g_program != 0, (int32_t)g_program);
    if (g_program == 0) {
        log_msg("stage-gpu: glCreateProgram failed");
        return 0;
    }

    /* 10. Shader attachment */
    idx = ck_begin("Shader attach");
    glAttachShader(g_program, g_vs);
    glAttachShader(g_program, g_fs);
    ck_end(idx, 1, 0);
    gl_check("glAttachShader");

    /* 11. Program linking */
    idx = ck_begin("Program link");
    glLinkProgram(g_program);
    ck_end(idx, 1, 0);
    gl_check("glLinkProgram");

    /* 12. Program link status */
    idx = ck_begin("Program link status");
    status = 0;
    glGetProgramiv(g_program, GL_LINK_STATUS, &status);
    if (status != GL_TRUE) {
        log_program_info_log(g_program, "program");
        ck_end(idx, 0, (int32_t)status);
        log_msg("stage-gpu: program link FAILED status=%d", (int)status);
        return 0;
    }
    ck_end(idx, 1, (int32_t)status);
    log_msg("stage-gpu: program linked OK");

    /* 13. Attribute binding / location lookup */
    idx = ck_begin("Attribute lookup");
    g_attr_pos = glGetAttribLocation(g_program, "a_pos");
    g_attr_color = glGetAttribLocation(g_program, "a_color");
    ck_end(idx, g_attr_pos >= 0 && g_attr_color >= 0, 0);
    log_msg("stage-gpu: a_pos=%d a_color=%d", (int)g_attr_pos, (int)g_attr_color);

    if (g_attr_pos < 0 || g_attr_color < 0)
        return 0;

    /* 14. Viewport setup */
    idx = ck_begin("Viewport setup");
    glViewport(0, 0, FRAME_WIDTH, FRAME_HEIGHT);
    ck_end(idx, 1, 0);

    g_shaders_ready = 1;
    return 1;
}

static int gpu_init(void)
{
    const char *prefix;
    int32_t rc;
    int32_t major = 0;
    int32_t minor = 0;
    EGLConfig config = NULL;
    EGLint num_configs = 0;
    EGLint egl_error = EGL_SUCCESS;
    int32_t mstart = 0;
    int index;
    int cfg_index;
    int egl_index;
    int config_accepted = 0;
    int32_t config_rc = 0;
    int i;

    const EGLint attribs[] = {
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 0,
        EGL_STENCIL_SIZE, 0,
        EGL_SAMPLE_BUFFERS, 0,
        EGL_SAMPLES, 0,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_NONE,
    };
    const EGLint ctx_attribs[] = {
        EGL_CONTEXT_CLIENT_VERSION, 2,
        EGL_NONE,
    };
    const EGLint window_attribs[] = {
        EGL_RENDER_BUFFER, EGL_BACK_BUFFER,
        EGL_NONE,
    };

    /* 1. Load a MATCHED Piglet + Shacc pair from ONE directory.
     *
     * Piglet and Shacc are a matched pair. libultraship loads both from the
     * same directory and never mixes them. Mixing a Piglet from one directory
     * with a Shacc from another can pair incompatible modules, so each
     * directory is tried in full: Piglet and Shacc must both load from it.
     * If either fails, Piglet is unloaded and the next directory is tried.
     *
     * Directory order follows the references (libultraship, SDL-PS4):
     *   /data/self/system/common/lib  (preferred, user-installed pair)
     *   /app0/assets/misc             (pair shipped inside the package)
     *   /app0/sce_module
     *   /<sandbox>/common/lib         (system location)
     */
    {
        const char *dirs[8];
        int ndirs = 0;
        char sandbox_dir[256];
        int di;
        int pair_found = 0;
        int32_t mstart2 = 0;

        prefix = sceKernelGetFsSandboxRandomWord();
        if (prefix == NULL)
            prefix = "";

        log_msg("stage-gpu: sandbox random word: \"%s\"%s", prefix,
                prefix[0] == '\0' ? " (empty: no sandbox directory will be tried)" : "");

        dirs[ndirs++] = "/data/self/system/common/lib";
        dirs[ndirs++] = "/app0/assets/misc";
        dirs[ndirs++] = "/app0/sce_module";
        if (prefix[0] != '\0') {
            snprintf(sandbox_dir, sizeof(sandbox_dir), "/%s/common/lib", prefix);
            dirs[ndirs++] = sandbox_dir;
        }
        dirs[ndirs] = NULL;

        g_piglet = -1;
        g_shacc = -1;
        g_mod_count = 0;
        g_module_load_rc = 0;

        index = ck_begin("Piglet module load");
        for (di = 0; dirs[di] != NULL && !pair_found && g_mod_count < MOD_ATTEMPTS_MAX; di++) {
            char ppath[512];
            char spath[512];
            int32_t ph;
            int32_t sh;
            ModuleAttempt *ma = &g_mod[g_mod_count];

            memset(ma, 0, sizeof(*ma));
            snprintf(ma->dir, sizeof(ma->dir), "%s", dirs[di]);
            snprintf(ppath, sizeof(ppath), "%s/libScePigletv2VSH.sprx", dirs[di]);
            snprintf(spath, sizeof(spath), "%s/libSceShaccVSH.sprx", dirs[di]);
            snprintf(ma->piglet_path, sizeof(ma->piglet_path), "%s", ppath);
            snprintf(ma->shacc_path, sizeof(ma->shacc_path), "%s", spath);

            log_msg("stage-gpu: trying matched pair in %s", dirs[di]);

            ph = (int32_t)sceKernelLoadStartModule(ppath, 0, NULL, 0, NULL, &mstart);
            ma->piglet_rc = ph;
            ma->piglet_loaded = (ph >= 0);
            log_msg("stage-gpu:   Piglet %s -> 0x%08X (%d)", ppath, (unsigned)ph, (int)ph);
            if (ph < 0) {
                ma->pair_ok = 0;
                g_module_load_rc = ph;
                g_mod_count++;
                continue;
            }

            sh = (int32_t)sceKernelLoadStartModule(spath, 0, NULL, 0, NULL, &mstart2);
            ma->shacc_rc = sh;
            ma->shacc_loaded = (sh >= 0);
            log_msg("stage-gpu:   Shacc  %s -> 0x%08X (%d)", spath, (unsigned)sh, (int)sh);
            if (sh < 0) {
                int32_t mstop = 0;
                sceKernelStopUnloadModule((uint32_t)ph, 0, NULL, 0, NULL, &mstop);
                ma->piglet_unloaded = 1;
                ma->pair_ok = 0;
                g_module_load_rc = sh;
                log_msg("stage-gpu:   Shacc missing in %s; pair rejected, Piglet unloaded", dirs[di]);
                g_mod_count++;
                continue;
            }

            g_piglet = ph;
            g_shacc = sh;
            pair_found = 1;
            ma->pair_ok = 1;
            g_module_load_rc = ph;
            log_msg("stage-gpu: matched pair selected from %s (Piglet=%d, Shacc=%d)",
                    dirs[di], g_piglet, g_shacc);
            g_mod_count++;
        }
        rc = (g_piglet >= 0) ? g_piglet : g_module_load_rc;
        if (rc == 0 && g_piglet < 0)
            rc = -1;
        ck_end(index, rc >= 0, rc);
        if (rc < 0) {
            log_msg("stage-gpu: no complete Piglet+Shacc pair found in any directory");
            return 0;
        }

        index = ck_begin("Shader compiler module load");
        ck_end(index, g_shacc >= 0, g_shacc);
        log_msg("stage-gpu: shader compiler module handle = %d", g_shacc);

        if (g_shacc < 0) {
            log_msg("stage-gpu: libSceShaccVSH.sprx could not be loaded; "
                    "GLSL compilation is not available.");
            return 0;
        }
    }

    /* 1c. Piglet shader-compiler patch: DISABLED on purpose.
     *
     * The SDL-PS4 (PacBrew/SDL) patch uses hardcoded offsets (0x5451F,
     * 0xB2DEC..0xB2E24) and its own source says:
     *   "XXX: patches below are given for Piglet module from 4.74 Devkit PUP"
     * These offsets are NOT verified for the retail Piglet module on firmware
     * 6.72. Applying them to an unverified module could write to the wrong
     * memory and crash or corrupt the process, so NO memory write is done here.
     *
     * A safe, supported alternative would be to load a matched Piglet + Shacc
     * pair from /data/self/system/common/lib (as libultraship does) and let
     * Piglet use its built-in compiler. On a stock retail 6.72 Piglet the
     * runtime compiler is absent, so glCompileShader may fail; that outcome
     * is reported by the shader checkpoints and is not a crash.
     *
     * The block below only LOCATES the Piglet module and logs its segment
     * layout for diagnostics. It performs no writes. */
    {
        OrbisKernelModule handles[256];
        size_t num_modules = 0;
        OrbisKernelModuleInfo pinfo;
        int pidx;
        size_t ki;
        int found = 0;

        memset(&pinfo, 0, sizeof(pinfo));
        pinfo.size = sizeof(pinfo);

        pidx = ck_begin("Piglet module patch");
        if (sceKernelGetModuleList(handles, 256, &num_modules) == 0) {
            for (ki = 0; ki < num_modules; ki++) {
                OrbisKernelModuleInfo tmp;
                memset(&tmp, 0, sizeof(tmp));
                tmp.size = sizeof(tmp);
                if (sceKernelGetModuleInfo(handles[ki], &tmp) == 0) {
                    if (strstr(tmp.name, "Pigletv2VSH") != NULL) {
                        pinfo = tmp;
                        found = 1;
                        break;
                    }
                }
            }
        }

        if (found) {
            log_msg("stage-gpu: Piglet module located: name=\"%s\" segments=%u",
                    pinfo.name, (unsigned)pinfo.segmentCount);
            for (ki = 0; ki < pinfo.segmentCount && ki < 8; ki++) {
                log_msg("stage-gpu:   seg[%u] addr=0x%016llX size=0x%08lX prot=0x%08X",
                        (unsigned)ki,
                        (unsigned long long)(uintptr_t)pinfo.segmentInfo[ki].address,
                        (unsigned long)pinfo.segmentInfo[ki].size,
                        (unsigned)pinfo.segmentInfo[ki].prot);
            }
            log_msg("stage-gpu: Piglet patch NOT applied: offsets unverified for FW 6.72; no memory writes");
        } else {
            log_msg("stage-gpu: Piglet module not found; patch not applied");
        }

        /* Safety gate: never write. */
        ck_skip(pidx, -2);
    }

    /* 2. Piglet memory configuration.
     *
     * The memory sizes that Piglet asks for decide whether it can start.
     * scePigletSetConfigurationVSH accepts almost any value and fails later,
     * inside eglGetDisplay, so the EGL display is the test of a candidate.
     *
     * The list, the order and the "needs a free direct block" values come
     * from the Ship of Harkinian PS4 port:
     *   alechurri/libultraship, branch ps4, src/ship/port/ps4/Ps4Platform.cpp,
     *   kPigletCandidates (six entries) and InitGraphics().
     *
     * Candidate fields:
     *   system shared MiB, video shared MiB, flexible MiB,
     *   draw command buffer MiB, lcue resource buffer MiB,
     *   largest free direct block needed in MiB (0 = no check).
     */
    static const PigletCandidate candidates[PGL_CANDIDATES] = {
        { 128u, 512u, 236u, 4u, 4u, 700u },
        { 128u, 512u, 208u, 4u, 4u, 700u },
        { 128u, 512u, 208u, 1u, 1u, 700u },
        {  64u, 128u, 208u, 1u, 1u,   0u },
        {  64u, 128u, 176u, 1u, 1u,   0u },
        {  64u, 128u,  64u, 1u, 1u,   0u },
    };

    log_memory("before the Piglet configuration");

    log_msg("stage-gpu: EGL type sizes: EGLNativeDisplayType %u bytes, "
            "EGLDisplay %u bytes, EGLint %u bytes",
            (unsigned)sizeof(EGLNativeDisplayType),
            (unsigned)sizeof(EGLDisplay),
            (unsigned)sizeof(EGLint));

    cfg_index = ck_begin("Piglet configuration");
    egl_index = ck_begin("EGL display");


    g_egl_arg = (int32_t)EGL_DEFAULT_DISPLAY;

    for (i = 0; i < PGL_CANDIDATES; i++) {
        const PigletCandidate *cand = &candidates[i];
        PigletAttempt         *att = &g_attempt[i];
        size_t                 block;

        memset(att, 0, sizeof(*att));
        att->system_mb   = cand->system_mb;
        att->video_mb    = cand->video_mb;
        att->flexible_mb = cand->flexible_mb;
        att->draw_mb     = cand->draw_mb;
        att->lcue_mb     = cand->lcue_mb;
        att->state       = ATTEMPT_NOT_TRIED;
        g_attempt_count  = i + 1;

        block = largest_free_direct_block();
        att->free_direct_mb = (uint32_t)MIB(block);

        /* A candidate that needs more direct memory than one free block
         * cannot work, so do not disturb Piglet with it. */
        if (cand->need_direct_mb != 0 &&
            block < ((size_t)cand->need_direct_mb << 20)) {
            att->state = ATTEMPT_SKIPPED;
            log_msg("stage-gpu: candidate %d of %d SKIPPED: it needs a free direct block of "
                    "%u MiB, the largest free block is %u MiB",
                    i + 1, PGL_CANDIDATES, (unsigned)cand->need_direct_mb, MIB(block));
            snprintf(g_last_line, sizeof(g_last_line), "candidate %d skipped: needs %u MiB free",
                     i + 1, (unsigned)cand->need_direct_mb);
            screen_update();
            continue;
        }

        memset(&g_config, 0, sizeof(g_config));
        g_config.size = sizeof(g_config);
        g_config.flags = ORBIS_PGL_FLAGS_USE_COMPOSITE_EXT |
                         ORBIS_PGL_FLAGS_USE_FLEXIBLE_MEMORY | 0x60;
        g_config.processOrder = 1;
        g_config.systemSharedMemorySize = (uint64_t)cand->system_mb << 20;
        g_config.videoSharedMemorySize = (uint64_t)cand->video_mb << 20;
        g_config.maxMappedFlexibleMemory = (uint64_t)cand->flexible_mb << 20;
        g_config.drawCommandBufferSize = cand->draw_mb << 20;
        g_config.lcueResourceBufferSize = cand->lcue_mb << 20;
        g_config.dbgPosCmd_0x40 = FRAME_WIDTH;
        g_config.dbgPosCmd_0x44 = FRAME_HEIGHT;
        g_config.dbgPosCmd_0x48 = 0;
        g_config.dbgPosCmd_0x4C = 0;
        g_config.unk_0x5C = 2;

        snprintf(g_last_line, sizeof(g_last_line), "trying Piglet candidate %d of %d",
                 i + 1, PGL_CANDIDATES);

        log_msg("stage-gpu: candidate %d of %d: flags=0x%08X system=%u MiB video=%u MiB "
                "flexible=%u MiB draw=%u MiB lcue=%u MiB, largest free direct block %u MiB",
                i + 1, PGL_CANDIDATES, (unsigned)g_config.flags,
                (unsigned)cand->system_mb, (unsigned)cand->video_mb,
                (unsigned)cand->flexible_mb, (unsigned)cand->draw_mb,
                (unsigned)cand->lcue_mb, MIB(block));
        screen_update();

        rc = scePigletSetConfigurationVSH(&g_config) ? 1 : 0;
        att->config_rc = rc;
        log_msg("stage-gpu: candidate %d scePigletSetConfigurationVSH -> %s (return %d)",
                i + 1, rc == 1 ? "accepted" : "REFUSED", rc);

        if (rc != 1) {
            att->state = ATTEMPT_CONFIG_REJECTED;
            log_memory("after the refused configuration");
            screen_update();
            continue;
        }
        config_accepted = 1;
        config_rc = rc;

        /* 3. EGL display for this configuration.
         *
         * eglGetDisplay takes an EGLNativeDisplayType. On Piglet that type is
         * "int" (see EGL/eglplatform.h, __PIGLET__, set by orbis/Pigletv2VSH.h),
         * EGL_DEFAULT_DISPLAY is (int)0, EGLDisplay is a "void *" and
         * EGL_NO_DISPLAY is NULL. A return of NULL means "no display"; it is not
         * an error number.
         *
         * The four values are printed one per line, and the error is read before
         * any other EGL call, so nothing can consume it first.
         */
        g_egl_error_before = (int32_t)eglGetError();  /* clear any earlier error */

        log_msg("stage-gpu: calling eglGetDisplay(%d) for candidate %d",
                (int)g_egl_arg, i + 1);

        g_display = eglGetDisplay((EGLNativeDisplayType)g_egl_arg);
        egl_error = (EGLint)eglGetError();   /* immediate: no EGL call in between */

        g_egl_return = (uintptr_t)g_display;
        g_egl_no_display = (uintptr_t)EGL_NO_DISPLAY;
        g_egl_error = (int32_t)egl_error;
        g_egl_checked = 1;
        att->egl_error = (int32_t)egl_error;

        log_msg("stage-gpu: [1] native display argument : %d (0x%08X)",
                (int)g_egl_arg, (unsigned)g_egl_arg);
        log_msg("stage-gpu: [2] eglGetDisplay returned : 0x%016llX",
                (unsigned long long)g_egl_return);
        log_msg("stage-gpu: [3] EGL_NO_DISPLAY           : 0x%016llX",
                (unsigned long long)g_egl_no_display);
        log_msg("stage-gpu: [4] eglGetError (immediate)  : 0x%04X %s",
                (unsigned)g_egl_error, egl_error_name(g_egl_error));
        log_msg("stage-gpu: eglGetError before the call: 0x%04X %s",
                (unsigned)g_egl_error_before, egl_error_name(g_egl_error_before));

        if (g_display == EGL_NO_DISPLAY) {
            att->state = ATTEMPT_DISPLAY_FAILED;
            log_msg("stage-gpu: candidate %d gave no EGL display; trying the next one", i + 1);
            log_memory("after the failed candidate");
            screen_update();
            continue;
        }

        att->state = ATTEMPT_OK;
        log_msg("stage-gpu: candidate %d of %d gave an EGL display: 0x%016llX",
                i + 1, PGL_CANDIDATES, (unsigned long long)g_egl_return);
        log_memory("after the successful candidate");
        break;
    }

    ck_end(cfg_index, config_accepted, config_rc);
    ck_end(egl_index, g_display != EGL_NO_DISPLAY, g_egl_error);

    if (g_display == EGL_NO_DISPLAY) {
        g_egl_fail = 1;
        g_pgl_all_failed = 1;

        if (g_egl_error == EGL_SUCCESS && config_accepted) {
            log_msg("stage-gpu: eglGetDisplay returned EGL_NO_DISPLAY and set NO EGL error "
                    "(0x3000 is EGL_SUCCESS). So 0x3000 did not cause the failure: Piglet "
                    "refused the display before it reported an EGL error.");
        }

        log_msg("stage-gpu: no EGL display with any of the %d Piglet configurations. "
                "The failure is inside Piglet library start. Read the \"[PIG]\" lines "
                "in /dev/klog with this report screen shown.", PGL_CANDIDATES);
        screen_update();
        return 0;
    }

    index = ck_begin("eglInitialize");
    rc = eglInitialize(g_display, &major, &minor) ? 0 : (int32_t)eglGetError();
    ck_end(index, rc == 0, rc);
    if (rc != 0)
        return 0;
    log_msg("stage-gpu: EGL version %d.%d", major, minor);

    index = ck_begin("eglBindAPI");
    rc = eglBindAPI(EGL_OPENGL_ES_API) ? 0 : (int32_t)eglGetError();
    ck_end(index, rc == 0, rc);
    if (rc != 0)
        return 0;

    index = ck_begin("eglChooseConfig");
    rc = eglChooseConfig(g_display, attribs, &config, 1, &num_configs) ? 0 : (int32_t)eglGetError();
    ck_end(index, rc == 0 && num_configs >= 1, rc);
    if (rc != 0 || num_configs < 1)
        return 0;

    index = ck_begin("eglCreateWindowSurface");
    g_surface = eglCreateWindowSurface(g_display, config, &g_window, window_attribs);
    rc = (g_surface != EGL_NO_SURFACE) ? 0 : (int32_t)eglGetError();
    ck_end(index, rc == 0, rc);
    if (rc != 0)
        return 0;

    index = ck_begin("eglCreateContext");
    g_context = eglCreateContext(g_display, config, EGL_NO_CONTEXT, ctx_attribs);
    rc = (g_context != EGL_NO_CONTEXT) ? 0 : (int32_t)eglGetError();
    ck_end(index, rc == 0, rc);
    if (rc != 0)
        return 0;

    index = ck_begin("eglMakeCurrent");
    rc = eglMakeCurrent(g_display, g_surface, g_surface, g_context) ? 0 : (int32_t)eglGetError();
    ck_end(index, rc == 0, rc);
    if (rc != 0)
        return 0;

    /* One swap per screen refresh, so the picture does not tear. */
    eglSwapInterval(g_display, 1);

    snprintf(g_gl_version, sizeof(g_gl_version), "%s",
             (const char *)glGetString(GL_VERSION));
    snprintf(g_gl_vendor, sizeof(g_gl_vendor), "%s",
             (const char *)glGetString(GL_VENDOR));
    snprintf(g_gl_renderer, sizeof(g_gl_renderer), "%s",
             (const char *)glGetString(GL_RENDERER));

    log_msg("stage-gpu: GL_VERSION  %s", g_gl_version);
    log_msg("stage-gpu: GL_VENDOR   %s", g_gl_vendor);
    log_msg("stage-gpu: GL_RENDERER %s", g_gl_renderer);

    gl_check("after context creation");

    if (!gpu_compile_shaders()) {
        log_msg("stage-gpu: shader compilation failed; see checkpoints above");
        return 0;
    }

    g_gpu_ready = 1;
    return 1;
}

static void gpu_shutdown(void)
{
    if (g_display != EGL_NO_DISPLAY) {
        eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);

        if (g_surface != EGL_NO_SURFACE)
            eglDestroySurface(g_display, g_surface);
        if (g_context != EGL_NO_CONTEXT)
            eglDestroyContext(g_display, g_context);

        eglTerminate(g_display);

        g_surface = EGL_NO_SURFACE;
        g_context = EGL_NO_CONTEXT;
        g_display = EGL_NO_DISPLAY;
    }

    g_gpu_ready = 0;

    /* Release GL objects while a context may still be current. */
    if (g_program != 0) {
        glDeleteProgram(g_program);
        g_program = 0;
    }
    if (g_vs != 0) {
        glDeleteShader(g_vs);
        g_vs = 0;
    }
    if (g_fs != 0) {
        glDeleteShader(g_fs);
        g_fs = 0;
    }

    if (g_piglet >= 0) {
        int32_t mstop = 0;

        sceKernelStopUnloadModule((uint32_t)g_piglet, 0, NULL, 0, NULL, &mstop);
        g_piglet = -1;
    }

    if (g_shacc >= 0) {
        int32_t mstop = 0;

        sceKernelStopUnloadModule((uint32_t)g_shacc, 0, NULL, 0, NULL, &mstop);
        g_shacc = -1;
    }
}

/* ------------------------------------------------------------------ */
/* GPU scene                                                           */
/* ------------------------------------------------------------------ */

static void run_gpu_scene(void)
{
    uint64_t start_us = sceKernelGetProcessTime();
    uint64_t last_measure_us = start_us;
    uint64_t last_frames = 0;
    uint64_t frame = 0;
    int index;

    log_msg("stage-gpu: scene start");

    index = ck_begin("GPU scene");

    while (g_gpu_ready) {
        uint64_t now;
        uint64_t elapsed;
        double seconds;

        pad_poll();

        if (pad_pressed(ORBIS_PAD_BUTTON_CIRCLE) ||
            pad_pressed(ORBIS_PAD_BUTTON_OPTIONS)) {
            log_msg("stage-gpu: stop button pressed, ending the scene");
            break;
        }

        now = sceKernelGetProcessTime();
        elapsed = now - start_us;
        seconds = (double)elapsed / 1000000.0;

        if (g_first_frame) {
            int draw_ok;
            int didx = ck_begin("First GPU draw call");
            gpu_render_frame(frame, seconds, g_scene_fps);
            draw_ok = g_triangle_drawn && g_triangle_setup_error == GL_NO_ERROR &&
                      g_triangle_draw_error == GL_NO_ERROR;
            if (!draw_ok) {
                log_msg("stage-gpu: first draw not accepted: drawn=%d setup=0x%04X draw=0x%04X "
                        "(shaders_ready=%d). A submitted draw is not proof of visible rendering.",
                        g_triangle_drawn, (unsigned)g_triangle_setup_error,
                        (unsigned)g_triangle_draw_error, g_shaders_ready);
            } else {
                log_msg("stage-gpu: first draw submitted without GL error; visibility is not verified");
            }
            {
                int32_t rc = (g_triangle_setup_error != GL_NO_ERROR)
                                 ? (int32_t)g_triangle_setup_error
                                 : (int32_t)g_triangle_draw_error;
                ck_end(didx, draw_ok, rc);
            }

            int sidx = ck_begin("EGL buffer swap");
            if (!eglSwapBuffers(g_display, g_surface)) {
                int32_t serr = (int32_t)eglGetError();
                log_msg("stage-gpu: eglSwapBuffers failed: 0x%08X", (unsigned)serr);
                ck_end(sidx, 0, serr);
                break;
            }
            ck_end(sidx, 1, 0);
            g_first_frame = 0;
        } else {
            gpu_render_frame(frame, seconds, g_scene_fps);
            if (!eglSwapBuffers(g_display, g_surface)) {
                log_msg("stage-gpu: eglSwapBuffers failed: 0x%08X", (unsigned)eglGetError());
                break;
            }
        }

        frame++;

        if (now - last_measure_us >= 1000000ULL) {
            double span = (double)(now - last_measure_us) / 1000000.0;

            g_scene_fps = (double)(frame - last_frames) / span;
            last_measure_us = now;
            last_frames = frame;

            log_msg("stage-gpu: %llu frames, %.1f FPS",
                    (unsigned long long)frame, g_scene_fps);
        }

        if (seconds >= (double)SCENE_SECONDS)
            break;
    }

    g_scene_frames = frame;
    g_scene_seconds = (double)(sceKernelGetProcessTime() - start_us) / 1000000.0;
    g_scene_done = g_scene_frames > 0;
    ck_end(index, g_scene_done, (int32_t)g_scene_frames);

    log_msg("stage-gpu: scene end, %llu frames in %.1f s",
            (unsigned long long)g_scene_frames, g_scene_seconds);
}

/* ------------------------------------------------------------------ */
/* Report screen                                                       */
/* ------------------------------------------------------------------ */

static void run_report_screen(void)
{
    uint64_t start_us;
    uint64_t frame = 0;

    if (!g_fb_ready) {
        log_msg("stage-gpu: no video output for the report screen, nothing to show");
        return;
    }

    start_us = sceKernelGetProcessTime();

    for (;;) {
        uint64_t now = sceKernelGetProcessTime();
        double seconds = (double)(now - start_us) / 1000000.0;

        pad_poll();

        if (pad_pressed(ORBIS_PAD_BUTTON_CROSS))
            break;
        if (seconds >= (double)REPORT_SECONDS)
            break;

        draw_checkpoints(g_buffers[g_active], frame, 1);
        video_push_frame((int64_t)frame);
        frame++;

        sceKernelUsleep(16000);
    }

    log_msg("stage-gpu: report screen done after %llu frames", (unsigned long long)frame);
}

/* ------------------------------------------------------------------ */
/* Main                                                                */
/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    int index;

    (void)argc;
    (void)argv;

    setvbuf(stdout, NULL, _IONBF, 0);
    log_open();

    log_msg("stage-gpu: %s v%s, built %s", APP_NAME, APP_VERSION, APP_BUILD_DATE);
    log_msg("stage-gpu: content id %s", APP_CONTENT_ID);

    /* The first two checkpoints have no screen yet: VideoOut must work
     * before anything can be shown. They still reach /dev/klog. */
    index = ck_begin("Application entry (main)");
    ck_end(index, 1, 0);

    if (video_init() != 0) {
        log_msg("stage-gpu: VideoOut setup failed, no screen is possible");
        sceKernelUsleep(5000000);
        sceSystemServiceLoadExec("exit", NULL);
        return 0;
    }

    log_msg("stage-gpu: CPU diagnostic screen is up");

    pad_open();

    if (gpu_init())
        run_gpu_scene();
    else
        log_msg("stage-gpu: GPU init stopped at checkpoint %d", g_ck_count);

    gpu_shutdown();

    log_msg("stage-gpu: resources released, showing the report");

    run_report_screen();

    pad_close();
    video_shutdown();

    log_msg("stage-gpu: requesting exit");

    sceSystemServiceLoadExec("exit", NULL);

    return 0;
}
