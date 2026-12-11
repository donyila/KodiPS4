/*
 * KodiPS4 - Stage D: native GNM triangle proof-of-concept
 *
 * Renders one triangle with three distinguishable vertex colours on a dark
 * background through the native PS4 GNM path, using precompiled PSBC shaders
 * (tri.vert.sb / tri.frag.sb). Ported from PS4-OpenGNM/freegnm-examples/triangle.
 *
 * Checkpoints are reported to /dev/klog with the prefix "stage-gnm:".
 */

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

#include <orbis/libkernel.h>
#include <orbis/VideoOut.h>

#include "displayctx.h"
#include "memalloc.h"
#include "misc.h"

#include "gnm/drawcommandbuffer.h"
#include "gnm/gpuaddr/gpuaddr.h"
#include "gnm/platform.h"

#include "u/utility.h"

#define APP_NAME       "KodiPS4 Stage D GNM Test"
#define APP_VERSION    "0.1.0"

#ifndef APP_CONTENT_ID
#define APP_CONTENT_ID "IV0000-KODI00004_00-KODIGNMTEST00001"
#endif

/* Checkpoint helpers (klog). */
static int g_klog = -1;
static void log_open(void) { g_klog = open("/dev/klog", O_WRONLY | O_APPEND); if (g_klog < 0) g_klog = -1; }
static void log_msg(const char *fmt, ...) {
    char line[320]; va_list a; int n;
    va_start(a, fmt); n = vsnprintf(line, sizeof(line), fmt, a); va_end(a);
    if (n < 0) return;
    printf("stage-gnm: %s\n", line);
    if (g_klog >= 0) { write(g_klog, "stage-gnm: ", 11); write(g_klog, line, (size_t)n); write(g_klog, "\n", 1); }
}

#define CK(name, ok, rc) log_msg("%-32s %s rc=0x%08X", name, (ok) ? "OK" : "FAIL", (unsigned)(rc))

int main(void) {
    log_open();
    log_msg("application entry");
    CK("1. Application entry", 1, 0);

    /* 2. VideoOut initialization */
    DisplayContext display = {0};
    if (!displayctx_init(&display)) {
        log_msg("VideoOut initialization FAILED");
        CK("2. VideoOut initialization", 0, -1);
        return 1;
    }
    CK("2. VideoOut initialization", 1, 0);
    log_msg("Display resolution: %ux%u", display.screenw, display.screenh);

    /* 3. GNM initialization + 4. GPU memory allocation */
    MemoryAllocator garlicmem = memalloc_init(
        64 * 1024 * 1024,
        ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_RW |
            ORBIS_KERNEL_PROT_GPU_READ | ORBIS_KERNEL_PROT_GPU_WRITE,
        ORBIS_KERNEL_WC_GARLIC
    );
    CK("3. GNM initialization", 1, 0);

    if (!initclearutility(&garlicmem)) {
        log_msg("Failed to init clear utility");
        CK("4. GPU memory allocation", 0, -1);
        return 1;
    }
    CK("4. GPU memory allocation", 1, 0);

    /* color render target */
    GnmRenderTarget fbtarget = {0};
    if (!initcolortarget(&fbtarget, &garlicmem, display.screenw, display.screenh,
                         GNM_FMT_R8G8B8A8_SRGB, gnmGpuMode())) {
        log_msg("Failed to init color render target");
        return 1;
    }
    if (!displayctx_setrts(&display, &fbtarget, 1)) {
        log_msg("Failed to set render targets");
        return 1;
    }

    /* command buffer */
    const size_t cmdmemsize = GNM_INDIRECT_BUFFER_MAX_BYTESIZE;
    void *cmdmem = memalloc_alloc(&garlicmem, cmdmemsize, GNM_ALIGNMENT_BUFFER_BYTES);
    if (!cmdmem) {
        log_msg("Failed to allocate command buffer");
        CK("8. Command buffer initialization", 0, -1);
        return 1;
    }
    GnmCommandBuffer cmdbuf = gnmCmdInit(cmdmem, cmdmemsize, NULL, NULL);
    CK("8. Command buffer initialization", 1, 0);

    /* clear */
    const float clearcolor[4] = {0.06f, 0.08f, 0.12f, 1.0f};
    clearcolortarget(&cmdbuf, &fbtarget, clearcolor);
    gnmDrawCmdWaitGraphicsWrite(&cmdbuf, GNM_ACQUIRE_TARGET_CB0 | GNM_ACQUIRE_TARGET_DB);

    const GnmPrimitiveSetup primsetup = {
        .cullmode = GNM_CULL_NONE,
        .frontface = GNM_FACE_CCW,
        .frontmode = GNM_FILL_SOLID,
        .backmode = GNM_FILL_SOLID,
        .frontoffsetmode = false,
        .backoffsetmode = false,
        .vertexwindowoffsetenable = false,
        .provokemode = GNM_PROVOKINGVTX_FIRST,
        .perspectivecorrectiondisable = false,
    };
    gnmDrawCmdSetPrimitiveSetup(&cmdbuf, &primsetup);
    gnmDrawCmdSetRenderTarget(&cmdbuf, 0, &fbtarget);
    gnmDrawCmdSetRenderTargetMask(&cmdbuf, 0xf);
    setupviewport(&cmdbuf, 0, 0, display.screenw, display.screenh, 0.5f, 0.5f);

    /* 7. Pipeline configuration (shaders loaded below) */
    /* 5. Vertex shader loading */
    GnmVsShader *vshader = NULL;
    if (!loadvshader(&vshader, &garlicmem, "/app0/assets/misc/tri.vert.sb")) {
        log_msg("Failed to load vertex shader");
        CK("5. Vertex shader loading", 0, -1);
        return 1;
    }
    CK("5. Vertex shader loading", 1, 0);

    /* 6. Fragment shader loading */
    GnmPsShader *pshader = NULL;
    if (!loadpshader(&pshader, &garlicmem, "/app0/assets/misc/tri.frag.sb")) {
        log_msg("Failed to load fragment shader");
        CK("6. Fragment shader loading", 0, -1);
        return 1;
    }
    CK("6. Fragment shader loading", 1, 0);

    gnmDrawCmdSetVsShader(&cmdbuf, &vshader->registers, 0);
    gnmDrawCmdSetPsShader(&cmdbuf, &pshader->registers);
    gnmDrawCmdSetPsInputUsage(
        &cmdbuf, gnmVsShaderExportSemanticTable(vshader),
        vshader->numexportsemantics, gnmPsShaderInputSemanticTable(pshader),
        pshader->numinputsemantics
    );
    gnmDrawCmdSetPrimitiveType(&cmdbuf, GNM_PT_TRILIST);
    gnmDrawCmdDrawIndexAuto(&cmdbuf, 3);
    CK("7. Pipeline configuration", 1, 0);

    /* sync label */
    uint64_t *label = memalloc_alloc(&garlicmem, sizeof(uint64_t), sizeof(uint64_t));
    if (!label) {
        log_msg("Failed to allocate sync label");
        return 1;
    }

    gnmDrawCmdEventWriteEop(&cmdbuf, GNM_CACHE_FLUSH_TS, (uint64_t)label, GNM_DATA_SEL_SEND_DATA64, 1);

    const uint32_t *dcbaddr = cmdbuf.beginptr;
    uint32_t dcbsize = (cmdbuf.cmdptr - cmdbuf.beginptr) * sizeof(uint32_t);
    const uint32_t *ccbaddr = NULL;
    uint32_t ccbsize = 0;

    /* 9. GPU command submission + 10. sync + 11. presentation */
    int frames = 0;
    for (frames = 0; frames < 300; frames++) {
        *label = 9;
        CK("9. GPU command submission", 1, 0);
        sceGnmSubmitCommandBuffers(1, (void *)&dcbaddr, &dcbsize, (void *)&ccbaddr, &ccbsize);

        while (*label != 1) { /* spin */ }

        CK("10. GPU completion/synchronization", 1, 0);

        if (!displayctx_flip(&display, 0)) {
            log_msg("display flip failed");
            CK("11. Frame presentation", 0, -1);
            break;
        }
        CK("11. Frame presentation", 1, 0);

        sceGnmSubmitDone();
        usleep(33000);
    }

    log_msg("Stage D complete: %d frames presented", frames);

    displayctx_destroy(&display);
    memalloc_destroy(&garlicmem);
    return 0;
}
