/*
 * KodiPS4 - Stage C: GPU render test
 *
 * This program proves that the PS4 GPU can draw and present a frame:
 *
 *   1. load the OpenGL ES 2.0 library (libScePigletv2VSH)
 *   2. create an EGL display, surface and OpenGL ES 2.0 context
 *   3. draw a scene on the GPU with viewport, scissor and clear calls
 *   4. present the frames with a vsynced buffer swap
 *   5. free every resource, unload the module and show a report screen
 *
 * Why no shader and no GNM:
 *
 * - The OpenOrbis toolchain has no GNM headers and no GNM sample. Its
 *   orbis/_types/gnm.h declares nothing usable, and it has no PSSL/PSBC
 *   shader compiler, so a GNM draw cannot be built from the toolchain alone.
 * - OpenGL ES 2.0 through libScePigletv2VSH needs no shader compiler, but
 *   on the PS4 glShaderBinary is the only way to provide a shader, and the
 *   system shader table symbol cannot be used from a plain C build.
 *
 * So this test uses the part of OpenGL ES that needs no shader program at
 * all. glClear writes whole rectangles of the GPU framebuffer, and
 * glScissor selects the rectangle, so solid rectangles, colour bars, a
 * moving object and even text (one clear per run of glyph pixels) are all
 * drawn by the GPU. If this works on the console, the GPU is initialized,
 * fed commands and presents correctly, and the next step is a shader.
 *
 * The CPU-drawn report screen shows every step and its result, so a failure
 * is visible on the screen and not only in the kernel log.
 *
 * Written against the public OpenOrbis headers.
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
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
#define APP_VERSION     "0.1.0"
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

/* Colours for the CPU report screen, A8B8G8R8 */
#define COL_BG          0xFF101820u
#define COL_PANEL       0xFF1C2630u
#define COL_TEXT        0xFFF0F0F0u
#define COL_DIM         0xFF8FA0B0u
#define COL_ACCENT      0xFF4FA3FFu
#define COL_GOOD        0xFF60D080u
#define COL_BAD         0xFFFF6060u

/* GPU scene length, and the report screen timeout */
#define SCENE_SECONDS   45
#define REPORT_SECONDS  90

/* ------------------------------------------------------------------ */
/* Step log                                                            */
/* ------------------------------------------------------------------ */

#define MAX_STEPS 12

typedef struct {
    char name[40];
    int ok;
    int32_t rc;
} GpuStep;

static GpuStep g_steps[MAX_STEPS];
static int g_step_count;

static void step(const char *name, int ok, int32_t rc)
{
    GpuStep *s;

    if (g_step_count >= MAX_STEPS)
        return;

    s = &g_steps[g_step_count++];
    snprintf(s->name, sizeof(s->name), "%s", name);
    s->ok = ok;
    s->rc = rc;

    printf("stage-gpu: %-28s %s rc=0x%08X\n", name, ok ? "OK  " : "FAIL", (unsigned)rc);
}

/* ------------------------------------------------------------------ */
/* GPU state                                                           */
/* ------------------------------------------------------------------ */

static int32_t       g_piglet = -1;

static EGLDisplay    g_display = EGL_NO_DISPLAY;
static EGLSurface    g_surface = EGL_NO_SURFACE;
static EGLContext    g_context = EGL_NO_CONTEXT;

static OrbisPglWindow g_window = { 0, 0, 0, 0 };
static OrbisPglConfig g_config;

static char          g_gl_version[96] = "";
static char          g_gl_vendor[96] = "";
static char          g_gl_renderer[96] = "";

static int           g_gpu_ready = 0;
static uint32_t      g_clear_calls = 0;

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

    if (scePadInit() != 0)
        return;

    params.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    if (sceUserServiceInitialize(&params) != 0)
        printf("stage-gpu: sceUserServiceInitialize failed\n");

    if (sceUserServiceGetInitialUser(&user_id) != 0)
        user_id = 0;

    g_pad = scePadOpen(user_id, 0, 0, NULL);
    if (g_pad < 0) {
        printf("stage-gpu: scePadOpen failed: 0x%08X\n", (unsigned)g_pad);
        g_pad = -1;
    }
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
/* GPU drawing: clear + scissor rectangles, no shader                   */
/* ------------------------------------------------------------------ */

static void gl_check(const char *where)
{
    GLenum err = glGetError();

    if (err != GL_NO_ERROR)
        printf("stage-gpu: %s -> GL error 0x%04X\n", where, (unsigned)err);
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
    int i;
    float bar_w = (float)FRAME_WIDTH / 8.0f;
    float t = (float)seconds;

    glViewport(0, 0, FRAME_WIDTH, FRAME_HEIGHT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    /* Background */
    gpu_clear_all(0x101820u);

    /* Header */
    gpu_rect(0.0f, 0.0f, (float)FRAME_WIDTH, 150.0f, 0x1C2630u);
    gpu_rect(0.0f, 150.0f, (float)FRAME_WIDTH, 6.0f, 0x4FA3FFu);

    /* Eight colour bars */
    for (i = 0; i < 8; i++) {
        static const uint32_t bar_colour[8] = {
            0xF0F0F0u, 0xF0D040u, 0x40D0D0u, 0x40A060u,
            0xD060D0u, 0xE05050u, 0x4FA3FFu, 0x000000u,
        };

        gpu_rect((float)i * bar_w, 190.0f, bar_w - 2.0f, 200.0f, bar_colour[i]);
    }

    /* Four rectangles in a row */
    for (i = 0; i < 4; i++) {
        static const uint32_t rect_colour[4] = {
            0x4FA3FFu, 0x40A060u, 0xF0D040u, 0x8060C0u,
        };

        gpu_rect(200.0f + (float)i * 400.0f, 450.0f, 300.0f, 120.0f, rect_colour[i]);
    }

    /* Moving object: a square that goes left and right and moves down */
    {
        float span = (float)FRAME_WIDTH - 260.0f;
        float phase = t * 0.5f;
        float frac = phase - (float)(int)phase;
        float x = (frac < 0.5f) ? (frac * 2.0f) : (2.0f - frac * 2.0f);
        float bob = (float)((int)(t * 2.0) % 2) * 60.0f;

        gpu_rect(60.0f + x * span, 620.0f + bob, 200.0f, 200.0f, 0xF09040u);
    }

    /* Progress bar that grows with time */
    {
        float progress = (float)(seconds / (double)SCENE_SECONDS);

        if (progress > 1.0f)
            progress = 1.0f;

        gpu_rect(60.0f, 860.0f, (float)FRAME_WIDTH - 120.0f, 40.0f, 0x1C2630u);
        gpu_rect(60.0f, 860.0f, ((float)FRAME_WIDTH - 120.0f) * progress, 40.0f, 0x60D080u);
    }

    /* Text, drawn with scissored clears */
    gpu_text(70.0f, 40.0f, "KodiPS4 GPU Test (Stage C)", 5.0f, 0xF0F0F0u);
    gpu_text(70.0f, 100.0f, "Renderer: OpenGL ES 2.0 on the PS4 GPU", 2.0f, 0x8FA0B0u);

    snprintf(line, sizeof(line), "GL_VERSION:  %s", g_gl_version);
    gpu_text(70.0f, 950.0f, line, 2.0f, 0xF0F0F0u);

    snprintf(line, sizeof(line), "GL_RENDERER: %s", g_gl_renderer);
    gpu_text(70.0f, 985.0f, line, 2.0f, 0xF0F0F0u);

    snprintf(line, sizeof(line), "Frame %llu   FPS %.1f   %dx%d vsync",
             (unsigned long long)frame, fps, FRAME_WIDTH, FRAME_HEIGHT);
    gpu_text(70.0f, 1020.0f, line, 2.0f, 0x8FA0B0u);

    gpu_text(70.0f, 1055.0f, "CIRCLE: stop the GPU scene", 2.0f, 0x8FA0B0u);

    gl_check("render frame");
}

static int gpu_init(void)
{
    char path[256];
    const char *prefix;
    int32_t rc;
    int32_t major = 0;
    int32_t minor = 0;
    EGLConfig config = NULL;
    EGLint num_configs = 0;
    EGLint egl_error = EGL_SUCCESS;
    int32_t mstart = 0;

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

    /* 1. The OpenGL ES 2.0 system library. */
    prefix = sceKernelGetFsSandboxRandomWord();
    if (prefix == NULL)
        prefix = "";

    snprintf(path, sizeof(path), "/%s/common/lib/libScePigletv2VSH.sprx", prefix);
    printf("stage-gpu: loading %s\n", path);
    rc = (int32_t)sceKernelLoadStartModule(path, 0, NULL, 0, NULL, &mstart);
    g_piglet = rc;
    step("load libScePigletv2VSH", rc >= 0, rc);
    if (rc < 0)
        return 0;

    /* 2. Piglet configuration. The values come from the OpenOrbis sample. */
    memset(&g_config, 0, sizeof(g_config));
    g_config.size = sizeof(g_config);
    g_config.flags = ORBIS_PGL_FLAGS_USE_COMPOSITE_EXT | ORBIS_PGL_FLAGS_USE_FLEXIBLE_MEMORY | 0x60;
    g_config.processOrder = 1;
    g_config.systemSharedMemorySize = 250u * 1024u * 1024u;
    g_config.videoSharedMemorySize = 512u * 1024u * 1024u;
    g_config.maxMappedFlexibleMemory = 170u * 1024u * 1024u;
    g_config.drawCommandBufferSize = 1u * 1024u * 1024u;
    g_config.lcueResourceBufferSize = 1u * 1024u * 1024u;
    g_config.dbgPosCmd_0x40 = FRAME_WIDTH;
    g_config.dbgPosCmd_0x44 = FRAME_HEIGHT;
    g_config.unk_0x5C = 2;

    rc = scePigletSetConfigurationVSH(&g_config) ? 1 : 0;
    printf("stage-gpu: config flags=0x%08X system=%u MB video=%u MB flexible=%u MB\n",
           (unsigned)g_config.flags,
           (unsigned)(g_config.systemSharedMemorySize / (1024u * 1024u)),
           (unsigned)(g_config.videoSharedMemorySize / (1024u * 1024u)),
           (unsigned)(g_config.maxMappedFlexibleMemory / (1024u * 1024u)));
    step("scePigletSetConfigurationVSH", rc == 1, rc);
    if (rc != 1)
        return 0;

    g_window.uID = 0;
    g_window.uWidth = FRAME_WIDTH;
    g_window.uHeight = FRAME_HEIGHT;

    /* 3. EGL display.
     *
     * eglGetDisplay takes an EGLNativeDisplayType. On Piglet that type is
     * "int" (see EGL/eglplatform.h, __PIGLET__), EGL_DEFAULT_DISPLAY is 0,
     * and EGLDisplay is a pointer. A return of EGL_NO_DISPLAY (NULL) means
     * "no display"; it is not an error number. The handle value and the EGL
     * error are printed on separate lines so they cannot be confused.
     */
    (void)eglGetError();  /* start from EGL_SUCCESS */

    printf("stage-gpu: EGL types: EGLNativeDisplayType %u bytes, "
           "EGL_DEFAULT_DISPLAY %d, EGLDisplay %u bytes\n",
           (unsigned)sizeof(EGLNativeDisplayType),
           (int)EGL_DEFAULT_DISPLAY,
           (unsigned)sizeof(EGLDisplay));

    g_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);

    egl_error = (EGLint)eglGetError();
    printf("stage-gpu: eglGetDisplay -> %p (EGL_NO_DISPLAY is %p), eglGetError 0x%04X\n",
           (void *)g_display, (void *)EGL_NO_DISPLAY, (unsigned)egl_error);

    if (g_display == EGL_NO_DISPLAY) {
        printf("stage-gpu: no EGL display. The module loaded and the configuration "
               "was accepted, so the compositor did not give Piglet its video memory. "
               "Check the param.sfo launch values (CATEGORY gde) and the "
               "\"[PIG] ... Out of memory\" lines in /dev/klog.\n");
        step("eglGetDisplay", 0, (int32_t)egl_error);
        return 0;
    }

    step("eglGetDisplay", 1, (int32_t)egl_error);

    rc = eglInitialize(g_display, &major, &minor) ? 0 : (int32_t)eglGetError();
    step("eglInitialize", rc == 0, rc);
    if (rc != 0)
        return 0;
    printf("stage-gpu: EGL version %d.%d\n", major, minor);

    rc = eglBindAPI(EGL_OPENGL_ES_API) ? 0 : (int32_t)eglGetError();
    step("eglBindAPI", rc == 0, rc);
    if (rc != 0)
        return 0;

    rc = eglChooseConfig(g_display, attribs, &config, 1, &num_configs) ? 0 : (int32_t)eglGetError();
    step("eglChooseConfig", rc == 0 && num_configs >= 1, rc);
    if (rc != 0 || num_configs < 1)
        return 0;

    g_surface = eglCreateWindowSurface(g_display, config, &g_window, window_attribs);
    rc = (g_surface != EGL_NO_SURFACE) ? 0 : (int32_t)eglGetError();
    step("eglCreateWindowSurface", rc == 0, rc);
    if (rc != 0)
        return 0;

    g_context = eglCreateContext(g_display, config, EGL_NO_CONTEXT, ctx_attribs);
    rc = (g_context != EGL_NO_CONTEXT) ? 0 : (int32_t)eglGetError();
    step("eglCreateContext", rc == 0, rc);
    if (rc != 0)
        return 0;

    rc = eglMakeCurrent(g_display, g_surface, g_surface, g_context) ? 0 : (int32_t)eglGetError();
    step("eglMakeCurrent", rc == 0, rc);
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

    printf("stage-gpu: GL_VERSION  %s\n", g_gl_version);
    printf("stage-gpu: GL_VENDOR   %s\n", g_gl_vendor);
    printf("stage-gpu: GL_RENDERER %s\n", g_gl_renderer);

    gl_check("after context creation");

    step("GPU context ready", 1, 0);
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

    if (g_piglet >= 0) {
        int32_t mstop = 0;

        sceKernelStopUnloadModule((uint32_t)g_piglet, 0, NULL, 0, NULL, &mstop);
        g_piglet = -1;
    }
}

/* ------------------------------------------------------------------ */
/* CPU report screen                                                   */
/* ------------------------------------------------------------------ */

static int          g_video = -1;
static OrbisKernelEqueue g_flip_queue = 0;
static void        *g_video_mem = NULL;
static off_t        g_direct_off = 0;
static size_t       g_direct_size = 0;
static uint32_t    *g_buffers[FRAME_BUFFERS] = { NULL, NULL };
static int          g_active = 0;

static double       g_scene_seconds = 0.0;
static uint64_t     g_scene_frames = 0;
static double       g_scene_fps = 0.0;
static int          g_scene_done = 0;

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

static int video_init(void)
{
    OrbisVideoOutBufferAttribute attr;
    void *buffers[FRAME_BUFFERS];
    int i;

    g_video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, NULL);
    if (g_video < 0) {
        printf("stage-gpu: sceVideoOutOpen failed: 0x%08X\n", (unsigned)g_video);
        return -1;
    }

    if (sceKernelCreateEqueue(&g_flip_queue, "kodi-ps4-gpu flip") < 0) {
        printf("stage-gpu: sceKernelCreateEqueue failed\n");
        return -1;
    }

    sceVideoOutAddFlipEvent(g_flip_queue, g_video, NULL);

    g_direct_size = (size_t)FRAME_BYTES * FRAME_BUFFERS;
    g_direct_size = (g_direct_size + DIRECT_ALIGN - 1) / DIRECT_ALIGN * DIRECT_ALIGN;

    if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), g_direct_size,
                                      DIRECT_ALIGN, 3, &g_direct_off) < 0) {
        printf("stage-gpu: sceKernelAllocateDirectMemory failed\n");
        return -1;
    }

    if (sceKernelMapDirectMemory(&g_video_mem, g_direct_size, 0x33, 0,
                                 g_direct_off, DIRECT_ALIGN) < 0) {
        printf("stage-gpu: sceKernelMapDirectMemory failed\n");
        sceKernelReleaseDirectMemory(g_direct_off, g_direct_size);
        g_direct_size = 0;
        return -1;
    }

    for (i = 0; i < FRAME_BUFFERS; i++) {
        g_buffers[i] = (uint32_t *)((uint8_t *)g_video_mem + (size_t)i * FRAME_BYTES);
        buffers[i] = g_buffers[i];
    }

    sceVideoOutSetBufferAttribute(&attr, PIXEL_FORMAT, TILING_MODE, ASPECT_RATIO,
                                  FRAME_WIDTH, FRAME_HEIGHT, FRAME_WIDTH);

    if (sceVideoOutRegisterBuffers(g_video, 0, buffers, FRAME_BUFFERS, &attr) < 0) {
        printf("stage-gpu: sceVideoOutRegisterBuffers failed\n");
        return -1;
    }

    sceVideoOutSetFlipRate(g_video, ORBIS_VIDEO_OUT_FLIP_60HZ);
    g_active = 0;
    return 0;
}

static void video_push_frame(int64_t frame_id)
{
    OrbisKernelEvent ev;
    OrbisVideoOutFlipStatus status;
    int count = 0;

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

static void video_shutdown(void)
{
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

static void draw_report(uint32_t *fb, uint64_t frame, double seconds)
{
    char line[192];
    int y = 230;
    int i;
    int ok = g_scene_done;

    memset(fb, 0, FRAME_BYTES);

    fill_rect(fb, 0, 0, FRAME_WIDTH, 150, COL_PANEL);
    fill_rect(fb, 0, 150, FRAME_WIDTH, 6, COL_ACCENT);

    draw_text(fb, 70, 30, APP_NAME " v" APP_VERSION, 5, COL_TEXT);
    draw_text(fb, 70, 95, "Stage C: GPU render test, " APP_BUILD_DATE, 2, COL_DIM);

    if (ok)
        draw_text(fb, 70, 180, "GPU RENDER PATH: PASS", 3, COL_GOOD);
    else
        draw_text(fb, 70, 180, "GPU RENDER PATH: FAIL, see the steps below", 3, COL_BAD);

    for (i = 0; i < g_step_count; i++) {
        snprintf(line, sizeof(line), "%-30s %s  0x%08X",
                 g_steps[i].name, g_steps[i].ok ? "OK  " : "FAIL",
                 (unsigned)g_steps[i].rc);
        draw_text(fb, 70, y, line, 2, g_steps[i].ok ? COL_GOOD : COL_BAD);
        y += 34;
    }

    y += 20;
    fill_rect(fb, 70, y, FRAME_WIDTH - 140, 3, COL_ACCENT);
    y += 20;

    snprintf(line, sizeof(line), "GPU frames presented: %llu",
             (unsigned long long)g_scene_frames);
    draw_text(fb, 70, y, line, 2, COL_TEXT);
    y += 34;

    snprintf(line, sizeof(line), "GPU scene: %.1f s, average %.1f FPS, %.0f clears per frame",
             g_scene_seconds, g_scene_fps,
             g_scene_frames ? (double)g_clear_calls / (double)g_scene_frames : 0.0);
    draw_text(fb, 70, y, line, 2, COL_TEXT);
    y += 34;

    snprintf(line, sizeof(line), "GL_VERSION:  %s", g_gl_version[0] ? g_gl_version : "none");
    draw_text(fb, 70, y, line, 2, COL_TEXT);
    y += 34;

    snprintf(line, sizeof(line), "GL_RENDERER: %s", g_gl_renderer[0] ? g_gl_renderer : "none");
    draw_text(fb, 70, y, line, 2, COL_TEXT);
    y += 34;

    snprintf(line, sizeof(line), "Content ID:  %s", APP_CONTENT_ID);
    draw_text(fb, 70, y, line, 2, COL_DIM);
    y += 34;

    snprintf(line, sizeof(line), "Report frame %llu, %.0f s of %d s",
             (unsigned long long)frame, seconds, REPORT_SECONDS);
    draw_text(fb, 70, y, line, 2, COL_DIM);

    fill_rect(fb, 0, FRAME_HEIGHT - 70, FRAME_WIDTH, 70, COL_PANEL);
    draw_text(fb, 70, FRAME_HEIGHT - 48, "CROSS: exit to the PS4 menu", 2, COL_ACCENT);
}

/* ------------------------------------------------------------------ */
/* Main                                                                */
/* ------------------------------------------------------------------ */

static void run_gpu_scene(void)
{
    uint64_t start_us = sceKernelGetProcessTime();
    uint64_t last_measure_us = start_us;
    uint64_t last_frames = 0;
    uint64_t frame = 0;

    printf("stage-gpu: scene start\n");

    while (g_gpu_ready) {
        uint64_t now;
        uint64_t elapsed;
        double seconds;

        pad_poll();

        if (pad_pressed(ORBIS_PAD_BUTTON_CIRCLE) ||
            pad_pressed(ORBIS_PAD_BUTTON_OPTIONS)) {
            printf("stage-gpu: stop button pressed, ending the scene\n");
            break;
        }

        now = sceKernelGetProcessTime();
        elapsed = now - start_us;
        seconds = (double)elapsed / 1000000.0;

        gpu_render_frame(frame, seconds, g_scene_fps);

        if (!eglSwapBuffers(g_display, g_surface)) {
            printf("stage-gpu: eglSwapBuffers failed: 0x%08X\n", (unsigned)eglGetError());
            break;
        }

        frame++;

        if (now - last_measure_us >= 1000000ULL) {
            double span = (double)(now - last_measure_us) / 1000000.0;

            g_scene_fps = (double)(frame - last_frames) / span;
            last_measure_us = now;
            last_frames = frame;

            printf("stage-gpu: %llu frames, %.1f FPS\n",
                   (unsigned long long)frame, g_scene_fps);
        }

        if (seconds >= (double)SCENE_SECONDS)
            break;
    }

    g_scene_frames = frame;
    g_scene_seconds = (double)(sceKernelGetProcessTime() - start_us) / 1000000.0;
    g_scene_done = g_scene_frames > 0;
    step("GPU scene", g_scene_done, (int32_t)g_scene_frames);

    printf("stage-gpu: scene end, %llu frames in %.1f s\n",
           (unsigned long long)g_scene_frames, g_scene_seconds);
}

static void run_report_screen(void)
{
    uint64_t start_us;
    uint64_t frame = 0;

    if (video_init() != 0) {
        printf("stage-gpu: no video output for the report screen\n");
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

        draw_report(g_buffers[g_active], frame, seconds);
        video_push_frame((int64_t)frame);
        frame++;

        sceKernelUsleep(16000);
    }

    video_shutdown();
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    setvbuf(stdout, NULL, _IONBF, 0);

    printf("stage-gpu: %s v%s, built %s\n", APP_NAME, APP_VERSION, APP_BUILD_DATE);
    printf("stage-gpu: content id %s\n", APP_CONTENT_ID);

    pad_open();

    if (gpu_init())
        run_gpu_scene();
    else
        printf("stage-gpu: GPU init stopped at step %d\n", g_step_count);

    gpu_shutdown();

    printf("stage-gpu: resources released, showing the report\n");

    run_report_screen();

    pad_close();

    printf("stage-gpu: requesting exit\n");

    sceSystemServiceLoadExec("exit", NULL);

    return 0;
}
