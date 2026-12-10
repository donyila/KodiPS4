/*
 * KodiPS4 - Stage B diagnostic
 *
 * The smallest application that can show something on the screen:
 *
 *   1. start and write to the kernel log
 *   2. open libSceVideoOut
 *   3. take direct memory and map it
 *   4. register two 1920x1080 buffers
 *   5. draw a test image with the CPU
 *   6. flip frames for 20 seconds
 *   7. return to the home screen
 *
 * It uses no controller, no user service, no GNM and no shader. If the main
 * application fails but this one runs, the fault is above this layer.
 *
 * Written against the public OpenOrbis headers.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>
#include <orbis/VideoOut.h>
#include <orbis/SystemService.h>

#include <orbis/_types/kernel.h>
#include <orbis/_types/video.h>

#include "font8x8.h"

#define APP_NAME        "KodiPS4 Stage B"
#define APP_VERSION     "0.1.0"
#define APP_BUILD_DATE  __DATE__ " " __TIME__

#ifndef APP_CONTENT_ID
#define APP_CONTENT_ID  "IV0000-KODI00002_00-KODIDIAG00000001"
#endif

#define FRAME_WIDTH     1920
#define FRAME_HEIGHT    1080
#define FRAME_DEPTH     4
#define FRAME_BUFFERS   2
#define FRAME_BYTES     (FRAME_WIDTH * FRAME_HEIGHT * FRAME_DEPTH)

/* Direct memory alignment, in bytes (2 MiB) */
#define DIRECT_ALIGN    0x200000

#define PIXEL_FORMAT    0x80000000
#define TILING_MODE     1
#define ASPECT_RATIO    0

#define COL_BG          0xFF101820u
#define COL_PANEL       0xFF1C2630u
#define COL_TEXT        0xFFF0F0F0u
#define COL_DIM         0xFF8FA0B0u
#define COL_ACCENT      0xFF4FA3FFu
#define COL_GOOD        0xFF60D080u

/* Run time before the application returns to the home screen. */
#define RUN_SECONDS     20

static int              g_video = -1;
static void            *g_video_mem = NULL;
static off_t            g_direct_off = 0;
static size_t           g_direct_size = 0;
static uint32_t        *g_buffers[FRAME_BUFFERS] = { NULL, NULL };
static int              g_active = 0;
static uint64_t         g_frame = 0;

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

static void draw_screen(uint32_t *fb)
{
    char line[128];

    memset(fb, 0, FRAME_BYTES);

    fill_rect(fb, 0, 0, FRAME_WIDTH, 150, COL_PANEL);
    fill_rect(fb, 0, 150, FRAME_WIDTH, 4, COL_ACCENT);

    draw_text(fb, 80, 40, APP_NAME, 5, COL_TEXT);
    draw_text(fb, 80, 96, "Stage B: visible output, no controller", 2, COL_DIM);

    draw_text(fb, 80, 220, "VIDEO OUTPUT IS WORKING", 4, COL_GOOD);

    draw_text(fb, 80, 300, "Application:   " APP_NAME " v" APP_VERSION, 2, COL_TEXT);
    draw_text(fb, 80, 332, "Build date:    " APP_BUILD_DATE, 2, COL_TEXT);
    draw_text(fb, 80, 364, "Content ID:    " APP_CONTENT_ID, 2, COL_TEXT);

    snprintf(line, sizeof(line), "VideoOut handle:  %d", g_video);
    draw_text(fb, 80, 420, line, 2, COL_TEXT);

    snprintf(line, sizeof(line), "Buffers:  %d x %dx%d A8B8G8R8", FRAME_BUFFERS,
             FRAME_WIDTH, FRAME_HEIGHT);
    draw_text(fb, 80, 452, line, 2, COL_TEXT);

    snprintf(line, sizeof(line), "Frame:  %llu", (unsigned long long)g_frame);
    draw_text(fb, 80, 484, line, 2, COL_TEXT);

    snprintf(line, sizeof(line), "Uptime:  %.1f s of %d s",
             (double)sceKernelGetProcessTime() / 1000000.0, RUN_SECONDS);
    draw_text(fb, 80, 516, line, 2, COL_TEXT);

    fill_rect(fb, 80, 600, FRAME_WIDTH - 160, 4, COL_ACCENT);
    fill_rect(fb, 80, 620, 240, 240, 0xFFFFFFFFu);
    fill_rect(fb, 340, 620, 240, 240, 0xFFFFFF00u);
    fill_rect(fb, 600, 620, 240, 240, 0xFF00FFFFu);
    fill_rect(fb, 860, 620, 240, 240, 0xFF00FF00u);
    fill_rect(fb, 1120, 620, 240, 240, 0xFFFF00FFu);
    fill_rect(fb, 1380, 620, 240, 240, 0xFFFF0000u);
    fill_rect(fb, 1640, 620, 200, 240, 0xFF0000FFu);

    draw_text(fb, 80, 900, "This window closes by itself after 20 seconds.", 2, COL_DIM);
    draw_text(fb, 80, 940, "If you can read this, the PKG and libSceVideoOut are correct.", 2, COL_ACCENT);

    fill_rect(fb, 0, FRAME_HEIGHT - 60, FRAME_WIDTH, 60, COL_PANEL);
    draw_text(fb, 80, FRAME_HEIGHT - 38, "Stage B diagnostic - no input, no GNM, no shaders", 2, COL_DIM);
}

/* ------------------------------------------------------------------ */
/* Main                                                                */
/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    OrbisVideoOutBufferAttribute attr;
    void *buffers[FRAME_BUFFERS];
    uint64_t start_us;
    uint64_t last_report_us;
    int i;
    int32_t rc;

    (void)argc;
    (void)argv;

    setvbuf(stdout, NULL, _IONBF, 0);

    printf("stage-b: start %s v%s, built %s\n", APP_NAME, APP_VERSION, APP_BUILD_DATE);
    printf("stage-b: content id %s\n", APP_CONTENT_ID);

    g_video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, NULL);
    printf("stage-b: sceVideoOutOpen -> 0x%08X\n", (unsigned)g_video);
    if (g_video < 0)
        return 1;

    g_direct_size = (size_t)FRAME_BYTES * FRAME_BUFFERS;
    g_direct_size = (g_direct_size + DIRECT_ALIGN - 1) / DIRECT_ALIGN * DIRECT_ALIGN;

    rc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), g_direct_size,
                                       DIRECT_ALIGN, 3, &g_direct_off);
    printf("stage-b: allocate %u bytes -> 0x%08X\n", (unsigned)g_direct_size, (unsigned)rc);
    if (rc < 0)
        return 1;

    rc = sceKernelMapDirectMemory(&g_video_mem, g_direct_size, 0x33, 0,
                                  g_direct_off, DIRECT_ALIGN);
    printf("stage-b: map -> 0x%08X, address %p\n", (unsigned)rc, g_video_mem);
    if (rc < 0)
        return 1;

    for (i = 0; i < FRAME_BUFFERS; i++) {
        g_buffers[i] = (uint32_t *)((uint8_t *)g_video_mem + (size_t)i * FRAME_BYTES);
        buffers[i] = g_buffers[i];
    }

    sceVideoOutSetBufferAttribute(&attr, PIXEL_FORMAT, TILING_MODE, ASPECT_RATIO,
                                  FRAME_WIDTH, FRAME_HEIGHT, FRAME_WIDTH);

    rc = sceVideoOutRegisterBuffers(g_video, 0, buffers, FRAME_BUFFERS, &attr);
    printf("stage-b: register buffers -> 0x%08X\n", (unsigned)rc);
    if (rc < 0)
        return 1;

    sceVideoOutSetFlipRate(g_video, ORBIS_VIDEO_OUT_FLIP_60HZ);

    printf("stage-b: drawing the first frame\n");

    start_us = sceKernelGetProcessTime();
    last_report_us = start_us;

    for (;;) {
        uint64_t now = sceKernelGetProcessTime();

        /* Flip the frame that was drawn last, then draw the other one. */
        if (g_frame != 0)
            sceVideoOutSubmitFlip(g_video, (g_active + 1) % FRAME_BUFFERS,
                                  ORBIS_VIDEO_OUT_FLIP_VSYNC, (int64_t)(g_frame - 1));
        else
            sceVideoOutSubmitFlip(g_video, g_active, ORBIS_VIDEO_OUT_FLIP_VSYNC, 0);

        draw_screen(g_buffers[g_active]);
        g_frame++;
        g_active = (g_active + 1) % FRAME_BUFFERS;

        if (now - last_report_us >= 5000000ULL) {
            printf("stage-b: alive, frame %llu\n", (unsigned long long)g_frame);
            last_report_us = now;
        }

        if (now - start_us >= (uint64_t)RUN_SECONDS * 1000000ULL)
            break;
    }

    printf("stage-b: done after %llu frames\n", (unsigned long long)g_frame);

    sceVideoOutUnregisterBuffers(g_video, 0);
    sceVideoOutClose(g_video);
    sceKernelReleaseDirectMemory(g_direct_off, g_direct_size);

    printf("stage-b: resources released, requesting exit\n");

    sceSystemServiceLoadExec("exit", NULL);

    return 0;
}
