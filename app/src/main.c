/*
 * KodiPS4 - Native Test
 *
 * A small native Orbis OS application. It draws with the CPU into a
 * libSceVideoOut display buffer and reads a DualShock 4 with libScePad.
 * It uses no GNM, no shaders and no Sony binaries.
 *
 * Written against the public OpenOrbis headers.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

#include <orbis/libkernel.h>
#include <orbis/VideoOut.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/SystemService.h>

#include <orbis/_types/kernel.h>
#include <orbis/_types/pad.h>
#include <orbis/_types/user.h>
#include <orbis/_types/video.h>

#include "font8x8.h"

#define APP_NAME        "KodiPS4 - Native Test"
#define APP_VERSION     "0.1.0"
#define APP_VERSION_SFO "01.00"
#define APP_BUILD_DATE  __DATE__ " " __TIME__

#ifndef APP_CONTENT_ID
#define APP_CONTENT_ID  "IV0000-KODI00001_00-KODIPS4NATIVE000"
#endif

/* Display */
#define FRAME_WIDTH     1920
#define FRAME_HEIGHT    1080
#define FRAME_DEPTH     4
#define FRAME_BUFFERS   2
#define FRAME_BYTES     (FRAME_WIDTH * FRAME_HEIGHT * FRAME_DEPTH)

/* Direct memory alignment, in bytes (2 MiB) */
#define DIRECT_ALIGN    0x200000

/* Pixel format and tiling as used by the OpenOrbis graphics sample. */
#define PIXEL_FORMAT    0x80000000
#define TILING_MODE     1
#define ASPECT_RATIO    0

/* Colours, A8B8G8R8 */
#define COL_BG          0xFF101820u
#define COL_PANEL       0xFF1C2630u
#define COL_TEXT        0xFFF0F0F0u
#define COL_DIM         0xFF8FA0B0u
#define COL_ACCENT      0xFF4FA3FFu
#define COL_SELECT      0xFF1E4E8Cu
#define COL_GOOD        0xFF60D080u

enum screen {
    SCREEN_MENU = 0,
    SCREEN_BARS,
    SCREEN_INPUT,
    SCREEN_ABOUT
};

static int              g_video = -1;
static OrbisKernelEqueue g_flip_queue = 0;
static void            *g_video_mem = NULL;
static off_t            g_direct_off = 0;
static size_t           g_direct_size = 0;
static uint32_t        *g_buffers[FRAME_BUFFERS] = { NULL, NULL };
static int              g_active = 0;

static int              g_pad = -1;
static uint32_t         g_buttons = 0;
static uint32_t         g_prev_buttons = 0;
static uint32_t         g_pressed = 0;
static float            g_left_x = 0.0f;
static float            g_left_y = 0.0f;
static int              g_pad_connected = 0;
static int              g_pad_ready = 0;

static uint64_t         g_frame = 0;
static uint64_t         g_start_us = 0;
static uint64_t         g_last_fps_us = 0;
static uint64_t         g_last_fps_frame = 0;
static float            g_fps = 0.0f;

static int              g_screen = SCREEN_MENU;
static int              g_cursor = 0;
static int              g_quit = 0;
static char             g_message[128] = "";

#define MENU_ITEMS 4
static const char *const g_menu[MENU_ITEMS] = {
    "Show colour bars",
    "Controller input test",
    "About this build",
    "Exit to PS4 menu"
};

/* ------------------------------------------------------------------ */
/* Video output                                                        */
/* ------------------------------------------------------------------ */

static int video_init(void)
{
    OrbisVideoOutBufferAttribute attr;
    void *buffers[FRAME_BUFFERS];
    int i;

    g_video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, NULL);
    if (g_video < 0) {
        printf("sceVideoOutOpen failed: 0x%08X\n", (unsigned)g_video);
        return -1;
    }

    if (sceKernelCreateEqueue(&g_flip_queue, "kodi-ps4-native flip") < 0) {
        printf("sceKernelCreateEqueue failed\n");
        return -1;
    }

    if (sceVideoOutAddFlipEvent(g_flip_queue, g_video, NULL) < 0) {
        printf("sceVideoOutAddFlipEvent failed\n");
        return -1;
    }

    g_direct_size = (size_t)FRAME_BYTES * FRAME_BUFFERS;
    g_direct_size = (g_direct_size + DIRECT_ALIGN - 1) / DIRECT_ALIGN * DIRECT_ALIGN;

    if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), g_direct_size,
                                      DIRECT_ALIGN, 3, &g_direct_off) < 0) {
        printf("sceKernelAllocateDirectMemory failed\n");
        return -1;
    }

    if (sceKernelMapDirectMemory(&g_video_mem, g_direct_size, 0x33, 0,
                                 g_direct_off, DIRECT_ALIGN) < 0) {
        printf("sceKernelMapDirectMemory failed\n");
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
        printf("sceVideoOutRegisterBuffers failed\n");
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

    if (g_direct_size != 0) {
        sceKernelReleaseDirectMemory(g_direct_off, g_direct_size);
        g_direct_size = 0;
        g_video_mem = NULL;
    }
}

/* ------------------------------------------------------------------ */
/* CPU drawing                                                         */
/* ------------------------------------------------------------------ */

static void put_pixel(uint32_t *fb, int x, int y, uint32_t colour)
{
    if (x < 0 || y < 0 || x >= FRAME_WIDTH || y >= FRAME_HEIGHT)
        return;
    fb[(size_t)y * FRAME_WIDTH + x] = colour;
}

static void fill_rect(uint32_t *fb, int x, int y, int w, int h, uint32_t colour)
{
    int ix, iy;

    for (iy = y; iy < y + h; iy++) {
        for (ix = x; ix < x + w; ix++)
            put_pixel(fb, ix, iy, colour);
    }
}

static void draw_frame_rect(uint32_t *fb, int x, int y, int w, int h, int t, uint32_t colour)
{
    fill_rect(fb, x, y, w, t, colour);
    fill_rect(fb, x, y + h - t, w, t, colour);
    fill_rect(fb, x, y, t, h, colour);
    fill_rect(fb, x + w - t, y, t, h, colour);
}

static void draw_glyph(uint32_t *fb, int x, int y, unsigned char ch, int scale, uint32_t colour)
{
    const uint8_t *glyph;
    int row, col;

    if (ch > 127)
        ch = '?';

    glyph = font8x8_basic[ch];

    for (row = 0; row < 8; row++) {
        for (col = 0; col < 8; col++) {
            if (glyph[row] & (1u << col))
                fill_rect(fb, x + col * scale, y + row * scale, scale, scale, colour);
        }
    }
}

static void draw_text(uint32_t *fb, int x, int y, const char *text, int scale, uint32_t colour)
{
    for (; *text != '\0'; text++) {
        draw_glyph(fb, x, y, (unsigned char)*text, scale, colour);
        x += 8 * scale;
    }
}

static int text_width(const char *text, int scale)
{
    return (int)strlen(text) * 8 * scale;
}

/* ------------------------------------------------------------------ */
/* Console state                                                       */
/* ------------------------------------------------------------------ */

static void pad_open(void)
{
    OrbisUserServiceInitializeParams params;
    int32_t user_id = 0;

    if (scePadInit() != 0) {
        printf("scePadInit failed\n");
        return;
    }

    params.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    if (sceUserServiceInitialize(&params) != 0)
        printf("sceUserServiceInitialize failed\n");

    if (sceUserServiceGetInitialUser(&user_id) != 0) {
        printf("sceUserServiceGetInitialUser failed, using user 0\n");
        user_id = 0;
    }

    g_pad = scePadOpen(user_id, 0, 0, NULL);
    if (g_pad < 0) {
        printf("scePadOpen failed: 0x%08X\n", (unsigned)g_pad);
        g_pad = -1;
        return;
    }

    g_pad_ready = 1;
    printf("pad handle %d for user %d\n", g_pad, user_id);
}

static void pad_poll(void)
{
    OrbisPadData data;

    g_prev_buttons = g_buttons;

    if (g_pad < 0)
        return;

    memset(&data, 0, sizeof(data));
    if (scePadReadState(g_pad, &data) != 0)
        return;

    g_buttons = data.buttons;
    g_left_x = data.leftStick.x;
    g_left_y = data.leftStick.y;
    g_pad_connected = (data.connected != 0) ? 1 : 0;
    g_pressed = g_buttons & ~g_prev_buttons;
}

static void pad_close(void)
{
    if (g_pad >= 0) {
        scePadClose(g_pad);
        g_pad = -1;
    }
}

/* ------------------------------------------------------------------ */
/* Screens                                                             */
/* ------------------------------------------------------------------ */

static const char *button_list(uint32_t buttons)
{
    static char buffer[160];
    size_t used = 0;

    buffer[0] = '\0';

    struct { uint32_t bit; const char *name; } names[] = {
        { ORBIS_PAD_BUTTON_UP,     "UP " },
        { ORBIS_PAD_BUTTON_DOWN,   "DOWN " },
        { ORBIS_PAD_BUTTON_LEFT,   "LEFT " },
        { ORBIS_PAD_BUTTON_RIGHT,  "RIGHT " },
        { ORBIS_PAD_BUTTON_CROSS,  "CROSS " },
        { ORBIS_PAD_BUTTON_CIRCLE, "CIRCLE " },
        { ORBIS_PAD_BUTTON_SQUARE, "SQUARE " },
        { ORBIS_PAD_BUTTON_TRIANGLE, "TRIANGLE " },
        { ORBIS_PAD_BUTTON_L1,     "L1 " },
        { ORBIS_PAD_BUTTON_R1,     "R1 " },
        { ORBIS_PAD_BUTTON_L2,     "L2 " },
        { ORBIS_PAD_BUTTON_R2,     "R2 " },
        { ORBIS_PAD_BUTTON_L3,     "L3 " },
        { ORBIS_PAD_BUTTON_R3,     "R3 " },
        { ORBIS_PAD_BUTTON_OPTIONS, "OPTIONS " },
        { ORBIS_PAD_BUTTON_TOUCH_PAD, "TOUCHPAD " },
    };
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if ((buttons & names[i].bit) == 0)
            continue;
        if (used + strlen(names[i].name) + 1 >= sizeof(buffer))
            break;
        memcpy(buffer + used, names[i].name, strlen(names[i].name) + 1);
        used += strlen(names[i].name);
    }

    if (used == 0)
        snprintf(buffer, sizeof(buffer), "(none)");

    return buffer;
}

static void draw_header(uint32_t *fb, const char *subtitle)
{
    fill_rect(fb, 0, 0, FRAME_WIDTH, 150, COL_PANEL);
    fill_rect(fb, 0, 150, FRAME_WIDTH, 4, COL_ACCENT);

    draw_text(fb, 80, 40, APP_NAME, 5, COL_TEXT);
    draw_text(fb, 80, 96, "Native Orbis OS test application", 2, COL_DIM);

    if (subtitle != NULL) {
        int w = text_width(subtitle, 3);
        draw_text(fb, FRAME_WIDTH - 80 - w, 60, subtitle, 3, COL_ACCENT);
    }
}

static void draw_footer(uint32_t *fb, const char *hint)
{
    fill_rect(fb, 0, FRAME_HEIGHT - 90, FRAME_WIDTH, 90, COL_PANEL);
    draw_text(fb, 80, FRAME_HEIGHT - 62, hint, 2, COL_DIM);
}

static void draw_menu(uint32_t *fb)
{
    int i;

    draw_header(fb, "v" APP_VERSION);

    draw_frame_rect(fb, 40, 180, 960, 500, 3, COL_PANEL);
    draw_text(fb, 80, 200, "MAIN MENU", 3, COL_ACCENT);
    draw_text(fb, 80, 240, "Use UP and DOWN to move, CROSS to select.", 2, COL_DIM);

    for (i = 0; i < MENU_ITEMS; i++) {
        int y = 320 + i * 90;

        if (i == g_cursor)
            fill_rect(fb, 70, y - 16, 900, 72, COL_SELECT);

        draw_text(fb, 90, y, i == g_cursor ? ">" : " ", 3, COL_ACCENT);
        draw_text(fb, 140, y, g_menu[i], 3, COL_TEXT);
    }

    draw_text(fb, 1040, 320, "RUNTIME STATUS", 2, COL_ACCENT);

    {
        OrbisVideoOutResolutionStatus res;
        char line[128];

        memset(&res, 0, sizeof(res));
        if (sceVideoOutGetResolutionStatus(g_video, &res) != 0) {
            res.width = FRAME_WIDTH;
            res.height = FRAME_HEIGHT;
        }

        snprintf(line, sizeof(line), "Display:  %ux%u", res.width, res.height);
        draw_text(fb, 1040, 360, line, 2, COL_TEXT);

        snprintf(line, sizeof(line), "Framebuffer:  %dx%d, %d buffers",
                 FRAME_WIDTH, FRAME_HEIGHT, FRAME_BUFFERS);
        draw_text(fb, 1040, 392, line, 2, COL_TEXT);

        snprintf(line, sizeof(line), "Frame:  %llu", (unsigned long long)g_frame);
        draw_text(fb, 1040, 424, line, 2, COL_TEXT);

        snprintf(line, sizeof(line), "FPS:  %.1f", g_fps);
        draw_text(fb, 1040, 456, line, 2, COL_TEXT);

        snprintf(line, sizeof(line), "Uptime:  %.1f s",
                 (double)(sceKernelGetProcessTime() - g_start_us) / 1000000.0);
        draw_text(fb, 1040, 488, line, 2, COL_TEXT);

        if (!g_pad_ready)
            draw_text(fb, 1040, 520, "Controller:  not available", 2, COL_DIM);
        else if (g_pad_connected)
            draw_text(fb, 1040, 520, "Controller:  connected", 2, COL_GOOD);
        else
            draw_text(fb, 1040, 520, "Controller:  waiting", 2, COL_DIM);

        draw_text(fb, 1040, 552, "VideoOut:  CPU framebuffer", 2, COL_TEXT);
        draw_text(fb, 1040, 584, "Renderer:  none (CPU text)", 2, COL_DIM);
    }

    if (g_message[0] != '\0')
        draw_text(fb, 80, 760, g_message, 2, COL_ACCENT);

    draw_footer(fb, "UP/DOWN: move    CROSS: select    CIRCLE: back");
}

static void draw_bars(uint32_t *fb)
{
    static const uint32_t bars[8] = {
        0xFFFFFFFFu, 0xFFFFFF00u, 0xFF00FFFFu, 0xFF00FF00u,
        0xFFFF00FFu, 0xFFFF0000u, 0xFF0000FFu, 0xFF000000u
    };
    int i;

    draw_header(fb, "COLOUR BARS");

    for (i = 0; i < 8; i++)
        fill_rect(fb, i * (FRAME_WIDTH / 8), 160, FRAME_WIDTH / 8, FRAME_HEIGHT - 260, bars[i]);

    draw_footer(fb, "Eight CPU-filled bars.   CIRCLE: back to menu");
}

static void draw_input(uint32_t *fb)
{
    char line[256];

    draw_header(fb, "INPUT TEST");

    draw_text(fb, 80, 210, "CONTROLLER INPUT", 3, COL_ACCENT);

    snprintf(line, sizeof(line), "Handle:  %d", g_pad);
    draw_text(fb, 80, 270, line, 2, COL_TEXT);

    snprintf(line, sizeof(line), "Connected:  %s", g_pad_connected ? "yes" : "no");
    draw_text(fb, 80, 302, line, 2, g_pad_connected ? COL_GOOD : COL_DIM);

    snprintf(line, sizeof(line), "Buttons:  %s", button_list(g_buttons));
    draw_text(fb, 80, 350, line, 3, COL_TEXT);

    snprintf(line, sizeof(line), "Left stick:  x %.2f   y %.2f", g_left_x, g_left_y);
    draw_text(fb, 80, 420, line, 3, COL_TEXT);

    snprintf(line, sizeof(line), "Raw button bits:  0x%08X", (unsigned)g_buttons);
    draw_text(fb, 80, 480, line, 2, COL_DIM);

    fill_rect(fb, 80, 540, 520, 6, COL_PANEL);
    fill_rect(fb, 80 + (int)((g_left_x + 1.0f) * 0.5f * 520.0f), 530, 6, 26, COL_ACCENT);

    draw_text(fb, 80, 620, "Press every button to check the mapping.", 2, COL_DIM);
    draw_text(fb, 80, 652, "CIRCLE returns to the menu.", 2, COL_DIM);

    draw_footer(fb, "CIRCLE: back to menu");
}

static void draw_about(uint32_t *fb)
{
    draw_header(fb, "ABOUT");

    draw_text(fb, 80, 210, "BUILD INFORMATION", 3, COL_ACCENT);

    draw_text(fb, 80, 270, "Application:   " APP_NAME, 2, COL_TEXT);
    draw_text(fb, 80, 302, "Version:       " APP_VERSION " (SFO " APP_VERSION_SFO ")", 2, COL_TEXT);
    draw_text(fb, 80, 334, "Build date:    " APP_BUILD_DATE, 2, COL_TEXT);
    draw_text(fb, 80, 366, "Title ID:      KODI00001", 2, COL_TEXT);
    draw_text(fb, 80, 398, "Content ID:    " APP_CONTENT_ID, 2, COL_TEXT);

    draw_text(fb, 80, 460, "TOOLCHAIN", 2, COL_ACCENT);
    draw_text(fb, 80, 492, "OpenOrbis PS4 Toolchain v0.5.4", 2, COL_TEXT);
    draw_text(fb, 80, 524, "Clang 18.1.8, lld 18.1.8, musl libc", 2, COL_TEXT);

    draw_text(fb, 80, 586, "GRAPHICS", 2, COL_ACCENT);
    draw_text(fb, 80, 618, "libSceVideoOut display buffers, CPU drawing", 2, COL_TEXT);
    draw_text(fb, 80, 650, "No GNM, no shaders, no GPU renderer", 2, COL_DIM);

    draw_text(fb, 80, 712, "This build has not been run on a console yet.", 2, COL_DIM);
    draw_text(fb, 80, 744, "Console testing is a manual step.", 2, COL_DIM);

    draw_footer(fb, "CIRCLE: back to menu");
}

static void draw_screen(uint32_t *fb)
{
    memset(fb, 0, FRAME_BYTES);

    switch (g_screen) {
    case SCREEN_BARS:  draw_bars(fb);  break;
    case SCREEN_INPUT: draw_input(fb); break;
    case SCREEN_ABOUT: draw_about(fb); break;
    case SCREEN_MENU:
    default:           draw_menu(fb);  break;
    }
}

/* ------------------------------------------------------------------ */
/* Input handling                                                      */
/* ------------------------------------------------------------------ */

static void quit_application(void)
{
    g_quit = 1;
}

static void handle_input(void)
{
    if (g_screen == SCREEN_MENU) {
        if (g_pressed & ORBIS_PAD_BUTTON_UP) {
            g_cursor = (g_cursor + MENU_ITEMS - 1) % MENU_ITEMS;
            g_message[0] = '\0';
        }
        if (g_pressed & ORBIS_PAD_BUTTON_DOWN) {
            g_cursor = (g_cursor + 1) % MENU_ITEMS;
            g_message[0] = '\0';
        }
        if (g_pressed & ORBIS_PAD_BUTTON_CROSS) {
            switch (g_cursor) {
            case 0:
                g_screen = SCREEN_BARS;
                break;
            case 1:
                if (g_pad_ready)
                    g_screen = SCREEN_INPUT;
                else
                    snprintf(g_message, sizeof(g_message),
                             "No controller handle. Start the app with a controller connected.");
                break;
            case 2:
                g_screen = SCREEN_ABOUT;
                break;
            case 3:
                quit_application();
                break;
            default:
                break;
            }
        }
        return;
    }

    if (g_pressed & ORBIS_PAD_BUTTON_CIRCLE)
        g_screen = SCREEN_MENU;
}

/* ------------------------------------------------------------------ */
/* Main                                                                */
/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    setvbuf(stdout, NULL, _IONBF, 0);

    printf("%s v%s\n", APP_NAME, APP_VERSION);
    printf("Build date: %s\n", APP_BUILD_DATE);

    g_start_us = sceKernelGetProcessTime();
    g_last_fps_us = g_start_us;

    if (video_init() != 0) {
        printf("Video output init failed, exiting\n");
        video_shutdown();
        return 1;
    }

    pad_open();

    while (!g_quit) {
        uint32_t *fb;
        uint64_t now;
        int64_t frame_id;

        pad_poll();
        handle_input();

        fb = g_buffers[g_active];
        draw_screen(fb);

        frame_id = (int64_t)g_frame;
        video_push_frame(frame_id);
        g_frame++;

        now = sceKernelGetProcessTime();
        if (now - g_last_fps_us >= 1000000ULL) {
            double seconds = (double)(now - g_last_fps_us) / 1000000.0;
            g_fps = (float)((double)(g_frame - g_last_fps_frame) / seconds);
            g_last_fps_us = now;
            g_last_fps_frame = g_frame;
        }
    }

    printf("Exiting after %llu frames\n", (unsigned long long)g_frame);

    pad_close();
    video_shutdown();

    /* Ask the system to return to the home screen. If the call fails,
       a normal return ends the process. */
    if (sceSystemServiceLoadExec("exit", NULL) == 0)
        return 0;

    return 0;
}
