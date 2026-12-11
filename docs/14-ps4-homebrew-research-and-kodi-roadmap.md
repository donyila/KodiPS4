# PS4 Homebrew Research and Kodi Roadmap (Revision 2)

Repository: `donyila/KodiPS4`
Branch: `freebuff/75ba26ef615539573c3c7a6d`
Document: `docs/14-ps4-homebrew-research-and-kodi-roadmap.md`

This document is the second, source-level research pass. It corrects factual
errors in revision 1, adds deep technical analysis of Stremio-PS4 and
love-ps4, and revises the Kodi architecture recommendation. No application
code was changed for this document.

## 1. Scope and constraints

- Work only on branch `freebuff/75ba26ef615539573c3c7a6d`.
- Main, Stage B, and Stage C remain untouched.
- Stage D TITLE_ID `KODI00004` and CONTENT_ID `IV0000-KODI00004_00-KODIGNMTEST00001`
  remain unchanged.
- The official root `icon.png` remains unchanged.
- No proprietary Sony files, firmware files, or restricted SDK binaries are added.
- No real hardware test was performed for this document beyond the user-provided
  console output.
- No application source code, Makefile, or PKG was changed.

## 2. Evidence labels used in this document

- **Confirmed on console**: observed on real PS4 hardware by the user.
- **Build-time validated**: verified by build, `readoelf`, `check_pkg.py`, or package
  extraction, but not on console.
- **Hypothesis**: not yet verified; stated as a candidate explanation.
- **Known limitation**: a constraint that is documented and not yet solved.
- **Unverified on 6.72**: no direct evidence on firmware 6.72.

## 3. Knowledge consolidated from the repository

### 3.1 Main application

Confirmed facts:
- The native application is built with the OpenOrbis toolchain (`OO_PS4_TOOLCHAIN`).
- The build uses clang 18 and ld.lld 18.
- The application launches as a `gd` (game) category package.
- The package contains `eboot.bin`, `sce_module/libc.prx`,
  `sce_module/libSceFios2.prx`, `sce_sys/about/right.sprx`, `sce_sys/param.sfo`,
  and `sce_sys/icon0.png`.
- The official root `icon.png` is never modified; `sce_sys/icon0.png` is derived
  from it during the build.

Relevant files: `app/Makefile`, `app/src/main.c`, `icon.png`.

### 3.2 Stage B - native VideoOut diagnostic

Confirmed on console:
- Stage B starts, writes to `/dev/klog`, opens `libSceVideoOut`, allocates direct
  memory, maps it, registers two 1920x1080 buffers, draws a test image with the
  CPU, and flips frames for about 20 seconds.
- This proves that native application startup, VideoOut, direct memory, buffer
  registration, CPU framebuffer drawing, and presentation work on the target
  firmware.

Relevant source files: `app/src/stage_b.c`, `app/src/font8x8.h`.

Relevant APIs: `sceVideoOutOpen`, `sceKernelCreateEqueue`,
`sceVideoOutAddFlipEvent`, `sceKernelAllocateDirectMemory`,
`sceKernelMapDirectMemory`, `sceVideoOutSetBufferAttribute`,
`sceVideoOutRegisterBuffers`, `sceVideoOutSetFlipRate`,
`sceVideoOutSubmitFlip`, `sceVideoOutGetFlipStatus`, `sceKernelWaitEqueue`.

Build-time validated: Stage B package builds and passes `check_pkg.py`.

### 3.3 Stage C - Piglet / EGL (CORRECTED)

This section was corrected. Revision 1 stated that Stage C rendered a real GLES2
triangle on the user's PS4. That statement was wrong.

What was actually confirmed on the user's PS4:
- Piglet module loading (`libScePigletv2VSH.sprx` and `libScePrecompiledShaders.sprx`).
- EGL display initialization (`eglGetDisplay`, `eglInitialize`).
- EGL configuration selection (`eglBindAPI(EGL_OPENGL_ES_API)`, `eglChooseConfig`).
- Window surface and context creation (`eglCreateWindowSurface`, `eglCreateContext`).
- `eglMakeCurrent` succeeding.

What was NOT confirmed on the user's PS4:
- A real GLES triangle render. No GPU draw was verified by the user's hardware test.

Known facts (unchanged):
- Piglet provides OpenGL ES 2.0 on PS4.
- Piglet runs only in system-category applications (`gde`), which receive less
  memory (about 768 MiB) than game-category applications (`gd`, about 4.5 GiB).
- Retail consoles do not have a runtime GLSL shader compiler. Shaders must be
  precompiled.
- The precompiled shader module is loaded from the console's system libraries, not
  bundled with the application.
- `eglSwapInterval(g_display, 0)` is used because `eglSwapBuffers` blocks forever
  on Piglet with vsync enabled.
- Controller input uses `scePadInit` and `scePadOpen`.

Relevant source files: `app/src/stage_gpu.c`, `app/Makefile` (GPU target).

Relevant APIs: `sceKernelLoadStartModule`, `scePigletSetConfigurationVSH`,
`eglGetDisplay`, `eglInitialize`, `eglBindAPI`, `eglChooseConfig`,
`eglCreateWindowSurface`, `eglCreateContext`, `eglMakeCurrent`, `eglSwapBuffers`,
`scePadInit`, `scePadOpen`, `scePadReadState`.

Unverified:
- Whether Piglet can be used in a `gd` package with reduced features.
- Whether Piglet is available on firmware 6.72 for all operations used by Stage C.
- Whether any GPU draw (triangle or otherwise) succeeds on the user's console.

### 3.4 Stage D - GNM

#### 3.4.1 Reference projects

- OpenGNM: `https://github.com/PS4-OpenGNM/opengnm`
  - Clean-rewrite PS4 GNM library with `sceGnm*` / `sceGpa*` drop-in API
    compatibility. License: MIT.
- freegnm-examples: `https://github.com/PS4-OpenGNM/freegnm-examples`
  - Contains the `triangle` example that Stage D was ported from.
  - Contains `shared/src/misc.c` with `initclearutility`, `loadvshader`,
    `loadpshader`, `clearcolortarget`, etc.
- opengnm-psbc: `https://github.com/PS4-OpenGNM/opengnm-psbc`
  - PSBC shader compiler. Commit pinned: `28697f007862427ebec54388ec972ce6e3545912`.
- opengnm-stack: `https://github.com/PS4-OpenGNM/opengnm-stack`
  - Umbrella repository tying together opengnm, freegnm-examples, opengnm-psbc,
    and vulkan-ps4.

#### 3.4.2 PSBC build procedure

Documented in `docs/13-stage-d-psbc-build.md`.

Host dependencies: Python 3.12.3, gcc/g++ 13.3.0, mako 1.4.3, PyYAML 6.0.4,
meson 1.12.1 + ninja 1.13.2 (optional), glslang 16.7.0 (`glslangValidator`).

Missing Mesa files are regenerated with official vendored Python generators
(Meson-equivalent). `config.mak` (gitignored) receives:
- `-D_POSIX_C_SOURCE=200809L`
- `-DBLAKE3_NO_SSE2 -DBLAKE3_NO_SSE41 -DBLAKE3_NO_AVX2 -DBLAKE3_NO_AVX512`

Build:
- `make -j4` produces `opengnm-psbc` and `libpsbc.a`.
- `OO_PS4_TOOLCHAIN=... make -f Makefile.orbis -j4` produces `libpsbc.orbis.a`.

Validation: `python3 tests/verify_sb.py` -> `ALL TESTS PASSED` (8 shader stages).

Shader compilation pipeline:
- `glslangValidator -V tri.vert.glsl -o tri.vert.spv`
- `glslangValidator -V tri.frag.glsl -o tri.frag.spv`
- `opengnm-psbc -s vertex -f tri.vert.spv -o tri.vert.sb`
- `opengnm-psbc -s fragment -f tri.frag.spv -o tri.frag.sb`

Result: `tri.vert.sb` (296 bytes), `tri.frag.sb` (248 bytes). Both have valid
PSSL/GNM headers.

Clear shader:
- Source: `app/assets/misc/clear.frag.glsl`
- Generated: `glslangValidator -V clear.frag.glsl -o clear.frag.spv`, then
  `opengnm-psbc -s fragment -f clear.frag.spv -o clear.frag.sb` (248 bytes).
- Packaged at `/app0/assets/misc/clear.frag.sb`.

#### 3.4.3 Stage D source files

- `app/src/stage_gnm.c` - application, checkpoints, VideoOut, GNM sequence.
- `app/src/misc.c` - `initclearutility`, `clearcolortarget`, `loadvshader`,
  `loadpshader`, `loadpshaderwithcode`, `initcolortarget`, `initdepthtarget`,
  `setupviewport`.
- `app/src/memalloc.c` / `memalloc.h` - garlic memory allocator.
- `app/src/displayctx.c` / `displayctx.h` - display context helpers (used by
  reference; Stage D uses raw VideoOut).
- `app/assets/misc/tri.vert.sb`, `tri.frag.sb`, `clear.frag.sb`,
  `clear.frag.glsl`.

#### 3.4.4 Memory configuration

- Allocator: `memalloc_init(64 * 1024 * 1024, ORBIS_KERNEL_PROT_CPU_READ |
  ORBIS_KERNEL_PROT_CPU_RW | ORBIS_KERNEL_PROT_GPU_READ |
  ORBIS_KERNEL_PROT_GPU_WRITE, ORBIS_KERNEL_WC_GARLIC)`.
- The allocator does not allocate the 64 MiB block at init time. The first
  `memalloc_alloc` call triggers `sceKernelAllocateDirectMemory` and
  `sceKernelMapDirectMemory`.
- Render target, command buffer (64 KiB aligned, `GNM_INDIRECT_BUFFER_MAX_BYTESIZE`),
  and sync label (8 bytes) are allocated through `memalloc_alloc`.
- The sync label is a `uint64_t*` in garlic memory.

#### 3.4.5 Render target

- `initcolortarget` uses `gpaFindOptimalSurface`, `gnmCreateRenderTarget`,
  `gnmRtCalcByteSize`, then `memalloc_alloc` for the framebuffer, then
  `gnmRtSetBaseAddr`.
- Format: `GNM_FMT_R8G8B8A8_SRGB`. Resolution: 1920x1080.

#### 3.4.6 Command buffer

- `gnmCmdInit(cmdmem, cmdmemsize, NULL, NULL)` initializes the command buffer.
- The buffer contains: clear (embedded fullscreen VS + clear PS), wait for
  graphics write, primitive setup, render target, viewport, vertex/fragment
  shaders, PS input usage, primitive type, draw, and EOP event.

#### 3.4.7 Pipeline

- Clear uses `GNM_EMBEDDED_VSH_FULLSCREEN` and `s_psclear` (loaded from
  `clear.frag.sb`).
- Triangle uses `tri.vert.sb` and `tri.frag.sb`.
- `gnmDrawCmdSetPrimitiveSetup`, `gnmDrawCmdSetRenderTarget`,
  `gnmDrawCmdSetRenderTargetMask`, `setupviewport`.

#### 3.4.8 GPU command submission

- `sceGnmSubmitCommandBuffers(1, (void *)&dcbaddr, &dcbsize, (void *)&ccbaddr,
  &ccbsize)`.
- Return value is captured and checked (0 = success).
- `sceGnmSubmitDone()` is called after presentation.

#### 3.4.9 GPU synchronization

- `*label = 9` before submission.
- `gnmDrawCmdEventWriteEop(&cmdbuf, GNM_CACHE_FLUSH_TS, (uint64_t)label,
  GNM_DATA_SEL_SEND_DATA64, 1)` writes 1 to the label on completion.
- A bounded wait polls `*label` with a 5-second timeout using
  `sceKernelGetProcessTimeCounter`.
- On timeout, the checkpoint reports `rc = *label` (the last observed value).

#### 3.4.10 Presentation

- Stage D does not use `displayctx`. It unregisters the CPU buffers, registers
  the GNM render target as a VideoOut buffer, calls `sceVideoOutSubmitFlip`,
  waits for the flip event, and calls `sceGnmSubmitDone`.

#### 3.4.11 Checkpoints

11 checkpoints, each reported on the CPU diagnostic screen and `/dev/klog` with
prefix `stage-gnm:`:
1. Application entry
2. VideoOut initialization
3. GNM clear-utility init
4. GPU memory allocation
5. Vertex shader loading
6. Fragment shader loading
7. Pipeline configuration
8. Command buffer initialization
9. GPU command submission
10. GPU completion/synchronization
11. Frame presentation

#### 3.4.12 Known Stage D failures and corrections

Failure A (resolved): checkpoint 3 reported `rc=0x00000000` but actually failed.
- Cause: `clear.frag.sb` was missing from `app/assets/misc/` and from the
  package. `initclearutility()` called `loadpshader()` on a non-existent file;
  `readfile()` returned a negative `sceKernelOpen` error. The boolean `false`
  was converted to `0`, hiding the real error.
- Correction: generated `clear.frag.sb` via the documented PSBC pipeline and
  added it to the package. Changed `loadvshader`/`loadpshader`/`initclearutility`
  to return real error codes. Commit: `f7bae62`.

Failure B (open): checkpoint 10 (GPU completion/synchronization) fails on real
PS4.
- User output: `[FAIL] 10. GPU completion/synchronization 0x00000009`.
- `0x00000009` is not an API error code. It is the value `9` written to
  `*label` before submission (`*label = 9;`). The checkpoint reports `*label`
  when the wait times out.
- This means the GPU never wrote `1` to the label. The command stream either
  did not execute the EOP event, or the CPU never observed the write.
- `sceGnmSubmitCommandBuffers` returned `0` (checkpoint 9 passed), so submission
  succeeded at the API level.
- Hypotheses (unverified):
  1. The EOP write targets a write-combined (WC) garlic address; the CPU poll
     may not observe the GPU write without a cache flush or fence.
  2. The GPU may have hung or rejected part of the command stream (clear with
     embedded VS + const buffer) before reaching the EOP.
  3. Firmware 6.72 may require a different submit/EOP sequence than the
     reference example (which was tested on a different firmware).
  4. The render target or command buffer address may not be correctly visible
     to the GPU.
- No code change has been made for this failure yet (research phase).

Build-time validated:
- The latest package builds, passes `readoelf` and `check_pkg.py`, and contains
  `clear.frag.sb` at `uroot/assets/misc/clear.frag.sb` (verified by extraction).
- Package SHA-256: `1615e167707b32b5685c496bd510df7d89c09dff3b85043616d13941ce082986`.
- Commit: `f7bae6264130cae1dc0844efd078905b724a0740`.

## 4. Correction log

The following factual corrections were made relative to revision 1 of this
document.

### C1. Stage C did not render a real GLES2 triangle

Revision 1 stated: "Stage C demonstrated a real GLES2 triangle on the actual
PS4 using Piglet." This is false.

Correction: Stage C confirmed only EGL initialization steps on the user's PS4
(module loading, `eglGetDisplay`, `eglInitialize`, `eglBindAPI`,
`eglChooseConfig`, `eglCreateWindowSurface`, `eglCreateContext`,
`eglMakeCurrent`). No GPU draw was confirmed. Every occurrence in this document
now distinguishes EGL initialization from successful GPU rendering. See
section 3.3.

### C2. Runtime shader compilation is not impossible on PS4

Revision 1 stated broadly that "retail consoles do not have a runtime GLSL
shader compiler" and "runtime shader compilation is unavailable on retail
consoles". This is imprecise.

Correction: four distinct mechanisms exist. See section 10 for the full
analysis:
1. Sony Shacc (`libSceShaccVSH.sprx`): runtime GLSL compiler, present on devkit
   firmware, absent on retail. Piglet's `glCompileShader` fails on retail
   without it.
2. Piglet's system-provided precompiled swordfish shaders: three programs only,
   no runtime compilation. Used by Stremio-PS4.
3. Mesa-based stacks (LÖVE for PS4): full runtime GLSL compilation through
   Mesa/Zink/RADV, with a shader cache on disk. Proven on real hardware.
4. PSBC-generated native GNM shader binaries: PC-side compilation
   (GLSL -> SPIR-V -> `.sb`), shipped with the app. No runtime compilation.
   Used by Stage D.

### C3. Firmware compatibility must not be assumed

Revision 1 implied that projects tested on firmware 11.02 or 13.02 are
compatible with firmware 6.72. This is not supported by evidence.

Correction: each project now records its exact firmware evidence. Compatibility
with 6.72 is labeled **Unverified on 6.72** unless there is direct evidence.
See section 11.

## 5. Stage D synchronization investigation (detailed)

### 5.1 Exact code path

File: `app/src/stage_gnm.c`, function `main()`.

Relevant sequence:
1. `*label = 9;`
2. `gnmDrawCmdEventWriteEop(&cmdbuf, GNM_CACHE_FLUSH_TS, (uint64_t)label,
   GNM_DATA_SEL_SEND_DATA64, 1);`
3. `sceGnmSubmitCommandBuffers(1, (void *)&dcbaddr, &dcbsize, (void *)&ccbaddr,
   &ccbsize);` returns `src`.
4. Checkpoint 9 records `src`.
5. Bounded wait:
   - `freq = sceKernelGetProcessTimeCounterFrequency();`
   - `start = sceKernelGetProcessTimeCounter();`
   - `timeout = freq * 5;`
   - `while (*label != 1) { if (counter - start > timeout) { timedout = 1; break; } }`
6. Checkpoint 10 records `syncok` and `timedout ? *label : 0`.

On the user's console, checkpoint 10 reported `0x00000009`, which means
`timedout == 1` and `*label == 9`. The GPU never changed the label.

### 5.2 Is `0x00000009` an API error?

No. It is the application-defined initial value of the sync label. The
`sceGnmSubmitCommandBuffers` call returned `0` (checkpoint 9). No API returned
`9`.

### 5.3 Comparison with the reference example

File: `/tmp/freegnm-examples/triangle/src/main.c` (commit
`ffd055563e5b849ebef1b276ba29e730199670f8`).

The reference example uses the same pattern:
- `*label = 9;`
- `gnmDrawCmdEventWriteEop(... GNM_CACHE_FLUSH_TS ..., (uint64_t)label,
  GNM_DATA_SEL_SEND_DATA64, 1);`
- `sceGnmSubmitCommandBuffers(1, &dcbaddr, &dcbsize, &ccbaddr, &ccbsize);`
- `while (*label != 1) { continue; }` (unbounded)
- `sceGnmSubmitDone();`

Differences in our implementation:
- We use a bounded wait with a 5-second timeout (the reference uses an unbounded
  spin).
- We include a clear pass (embedded VS + clear PS + const buffer) before the
  triangle.
- We register the render target with VideoOut manually instead of using
  `displayctx_setrts`.
- We initialized VideoOut with CPU buffers first, then unregistered them to
  register the GNM target.

These differences are candidates but are not confirmed causes.

### 5.4 Memory and cache considerations

- The sync label is allocated from garlic memory with
  `memalloc_alloc(&garlicmem, sizeof(uint64_t), sizeof(uint64_t))`.
- The allocator uses `ORBIS_KERNEL_WC_GARLIC` (write-combined). WC memory is
  optimized for CPU writes and GPU reads.
- CPU reads of WC memory may not reflect GPU writes promptly without a memory
  fence or cache operation.
- The reference example uses the same allocator and the same WC policy and
  reportedly works, so this alone is not a confirmed cause.
- Hypothesis: on firmware 6.72, an explicit cache invalidate or fence may be
  needed after the GPU write.

### 5.5 Command submission correctness

- `sceGnmSubmitCommandBuffers` takes `void* dcbaddrs[]` and `uint32_t*
  dcbbytesizes`. We pass `(void *)&dcbaddr` (address of a single pointer) and
  `&dcbsize`. This matches the reference example.
- The return value is `0` on the user's console, so the API accepted the
  submission.
- Whether the GPU actually executed the command buffer cannot be determined from
  the API return value alone.

### 5.6 Conclusion for this phase

The exact mechanism is not yet proven. The most likely candidates are:
1. The GPU did not reach the EOP event (command stream hang or rejection before
   it).
2. The CPU did not observe the GPU's write due to WC memory coherency.

This requires further source comparison and possibly a minimal test that submits a
trivial command buffer (clear only, or EOP only) to isolate the failure. That
work is deferred to the implementation phase.

## 6. Open-source PS4 homebrew projects inspected

### 6.1 PS4-OpenGNM / freegnm-examples / opengnm-psbc / opengnm-stack

- URLs: `https://github.com/PS4-OpenGNM/opengnm`,
  `https://github.com/PS4-OpenGNM/freegnm-examples`,
  `https://github.com/PS4-OpenGNM/opengnm-psbc`,
  `https://github.com/PS4-OpenGNM/opengnm-stack`
- License: MIT.
- Inspected source: `freegnm-examples/triangle/src/main.c`,
  `shared/src/misc.c`, `shared/src/displayctx.c`, `shared/src/memalloc.c`,
  `Makefile`.
- Findings:
  - Native GNM triangle with clear pass, triangle draw, EOP sync, flip, and
    `sceGnmSubmitDone`.
  - Precompiled shaders (`.sb`) loaded from `/app0/assets/misc/`.
  - Shader compilation via PSBC from GLSL through SPIR-V.
  - `displayctx` helpers for VideoOut and render-target registration.
  - Memory allocation via direct memory with WC garlic.
- Reuse: direct reuse of patterns; code is MIT-licensed. Stage D is already
  ported from this.
- Firmware evidence: examples do not state a specific firmware range; they are
  tested on jailbroken consoles with GoldHEN. **Unverified on 6.72.**

### 6.2 Stremio-PS4

- URL: `https://github.com/Navinas3460/Stremio-PS4`
- Commit inspected: `6187b8d9eaf8513b2d820111e35620cabf8ddabd`
- License: GPL-3.0 (see `LICENSE`). Bundles third-party code with its own
  licenses (FFmpeg LGPL-2.1, HarfBuzz MIT, Inter/Noto OFL, stb public
  domain/MIT, stremio-core MIT, fontTools MIT).
- Firmware evidence: header comment in `src/platform/platform_ps4.cpp` states
  "Verified on FW 11.02." **Unverified on 6.72.**
- Category: `gde` (system app) for Piglet privileges.

Findings (summary):
- Uses Piglet (EGL/GLES 2.0) and precompiled "swordfish" system shaders.
- No runtime GLSL compilation; YUV-to-RGBA conversion is done on the CPU with
  SSE2.
- DualShock 4 input via `scePad*`.
- Networking via libSceHttp (PS4) or libcurl (desktop).
- Runs in `gde` category (system app) to get Piglet privileges.

Reuse: strong reference for Piglet lifecycle, EGL sequence, precompiled shader
loading, input, and networking. Category (`gde`) and memory limits must be
respected.

Relevance to Kodi: Piglet path gives a working GLES2 renderer but limited
shaders and less memory. Good for UI, not for heavy 3D or Kodi's shader set.

Deep inspection: section 7.

### 6.3 love-ps4 (LÖVE 11.5)

- URL: `https://github.com/tomasmorello/love-ps4`
- Commit inspected: `49a36cc40e4cf9c3bdcd6b78f9b6535fab98a5f0`
- License: zlib for the port's own code; third-party components keep their
  licenses.
- Firmware evidence: requires GoldHEN; no narrow firmware range stated. Gen1Recomp
  runs end to end on real hardware. **Unverified on 6.72 specifically.**

Findings (summary):
- Runs on GoldHEN; uses Mesa (zink on RADV) for OpenGL 4.6 Core.
- GLSL is compiled at runtime with a shader cache on disk.
- Audio via openal-soft over `sceAudioOut` (48 kHz).
- DualShock 4 via SDL.
- Filesystem under `/data/love/`.
- Does not specify a narrow firmware range; requires GoldHEN.

Reuse: demonstrates that a full Mesa/Vulkan stack with runtime GLSL is possible
on PS4. Very heavy dependency and large port. Reuse as architecture reference,
not direct code.

Relevance to Kodi: could provide a complete GL renderer with runtime shaders, but
maintenance and build complexity are high.

Deep inspection: section 9.

### 6.4 PS4GL_GNM

- URL: `https://github.com/markabrazuk336-maker/PS4GL_GNM`
- License: check repository.
- Inspected: README, source layout (`src/ps4gl.cpp`, `src/ps4gl_heap.c`).
- Findings:
  - OpenGL ES-style driver on top of GNM (PM4 command packets).
  - Its own GLSL-to-GCN shader compiler runs on the PC (stock LLVM).
  - Works in `gd` category (about 4.5 GiB memory).
  - Cube sample ran on PS4 Pro at 60 FPS; not tested on base PS4.
- Reuse: candidate for a `gd`-category GL-like renderer without Piglet. Young
  project, limited features, base PS4 untested.
- Relevance to Kodi: could bridge GNM and a higher-level GL API, but maturity is
  unproven. **Unverified on 6.72 and on base PS4.**

### 6.5 SRB2-PS4

- URL: `https://github.com/iHaiDeeZ/SRB2-PS4`
- Inspected: README.
- Findings:
  - Software renderer scaled into VideoOut buffers.
  - SDL2 audio (`sceAudioOut`, 48 kHz) and SDL2 input (DualShock 4).
  - Explicitly notes that SDL's PS4 video driver needs Piglet's runtime shader
    compiler, which retail consoles lack.
  - Supports firmware 4.74-11.00 (per changelog references).
- Reuse: reference for SDL2 audio/input and software rendering fallback. Good
  fallback if GPU rendering fails.
- Relevance to Kodi: software fallback path. **Unverified on 6.72 (range ends at
  11.00).**

### 6.6 PS4 Player (Lapy)

- URL: `https://github.com/Lapy055/PS4Player` (via GameBrew).
- Findings:
  - Unity-based media player; supports 5.00-11.00; plays MP4/MOV.
- Reuse: limited; useful as a compatibility reference.
- **Unverified on 6.72.**

### 6.7 PS4-OpenOrbis-Mono

- URL: `https://github.com/marcussacana/PS4-OpenOrbis-Mono`
- Findings:
  - Mono/.NET entry point for PS4 homebrew; tested on FW 6.72 and 9.00.
  - Uses OrbisGL.
- Reuse: reference for higher-level language runtimes; not directly relevant to
  native C++ Kodi.
- Firmware evidence: direct evidence on 6.72.

### 6.8 AJ-GeforceNow-PS4

- URL: `https://github.com/AJfiles/AJ-GeforceNow-PS4`
- Findings:
  - Native C++ app streaming H.264 via WebRTC/libpeer; decodes with FFmpeg and
    presents via `libSceVideoOut`.
  - Demonstrates video decode + VideoOut presentation on PS4.
- Reuse: strong reference for video playback pipeline (FFmpeg decode ->
  VideoOut), which is directly relevant to Kodi video playback.
- Firmware evidence: not stated precisely. **Unverified on 6.72.**

## 7. Stremio-PS4 technical deep dive

This section is based on direct inspection of the source at commit
`6187b8d9eaf8513b2d820111e35620cabf8ddabd`.

### 7.1 Platform layer (Piglet and EGL)

File: `src/platform/platform_ps4.cpp`.

Module loading:
- Loads `libScePigletv2VSH.sprx` and `libScePrecompiledShaders.sprx` from the
  sandbox path `/<random>/common/lib/`.
- Loads FreeType as `ORBIS_SYSMODULE_FREETYPE_OL`.
- Loads System Service as `ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE`.
- UserService and Pad are loaded before `sceUserServiceInitialize` (crash
  otherwise).

Piglet configuration (actual values used):
- `ORBIS_PGL_FLAGS_USE_COMPOSITE_EXT | ORBIS_PGL_FLAGS_USE_FLEXIBLE_MEMORY | 0x60`
- `systemSharedMemorySize = 128 * 1024 * 1024` (128 MB)
- `videoSharedMemorySize = 256 * 1024 * 1024` (256 MB)
- `maxMappedFlexibleMemory = 170 * 1024 * 1024` (170 MB)
- `drawCommandBufferSize = 1 * 1024 * 1024` (1 MB)
- `lcueResourceBufferSize = 1 * 1024 * 1024` (1 MB)
- `processOrder = 1`

Stremio reduced these from the OpenOrbis sample's 250 + 512 MB because the
larger values left no memory for the video decoder (AvPlayer allocations failed
with `0x80020023`).

EGL sequence:
1. `scePigletSetConfigurationVSH(&cfg)` (must succeed).
2. `eglGetDisplay(EGL_DEFAULT_DISPLAY)`.
3. `eglInitialize(display, &major, &minor)`.
4. `eglBindAPI(EGL_OPENGL_ES_API)`.
5. `eglSwapInterval(display, 0)` (vsync on blocks forever).
6. `eglChooseConfig` with RGBA8 + GLES2 + window surface.
7. `eglCreateWindowSurface` with `OrbisPglWindow { 0, width, height }`.
8. `eglCreateContext` with `EGL_CONTEXT_CLIENT_VERSION = 2`.
9. `eglMakeCurrent(display, surface, surface, context)`.

Teardown: not explicitly shown beyond process exit; Piglet memory is direct
memory reserved up front.

### 7.2 Rendering (swordfish shaders)

File: `src/render/renderer.h`, `src/render/renderer.cpp`.

Only three programs, all built on Sony's precompiled "swordfish" shaders:
- `vpBasic.vert` + `fpSolidColor.frag` -> rectangles (uniform `fillColor`).
- `vpBasic.vert` + `fpAlphaTexture.frag` -> images (uniforms `texture`, `alpha`).
- `vpBasic.vert` + `fpAlphaColor.frag` -> text and rounded corners
  (texture alpha x fillColor).

Both matrices stay identity; vertices are transformed on the CPU into clip
space. Quads sharing a program, texture, and colour are batched into a single
draw call.

Shapes supported: rectangles, rounded rectangles, images (cover and stretch),
rounded corners (via background-coloured caps), vertical fades, text, and
transforms (scale about a point plus global opacity).

Key limitation: translucent text is pre-blended toward the backdrop because
`fpAlphaColor` ignores the fill colour's alpha.

### 7.3 Texture upload and alignment

File: `src/render/renderer.cpp` (`make_texture`), `docs/ARCHITECTURE.md`.

- Textures are uploaded with `glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0,
  GL_RGBA, GL_UNSIGNED_BYTE, rgba)`.
- Linear filtering, clamp-to-edge.
- Alignment requirement: uploading a 1436-pixel-wide video frame took about
  50 ms per frame; padded to 1440 it took 1.7 ms.
- The FFmpeg player pads frame rows to a multiple of 32 pixels
  (`TEXTURE_ALIGN = 32`) and draws only the picture's columns
  (`Texture::shown_width`).

### 7.4 Frame timing

File: `src/platform/platform_ps4.cpp` (`present`).

- `eglSwapBuffers` blocks forever with vsync on Piglet.
- `eglSwapInterval(display, 0)` disables vsync.
- The app caps itself at 60 fps using `sceKernelUsleep` based on
  `sceKernelGetProcessTime`.
- `g_last_present` tracks the last present time.

### 7.5 Piglet memory reservations and configuration

See 7.1. Summary: 128 MB system shared + 256 MB video shared + 170 MB max
mapped flexible + 1 MB draw command buffer + 1 MB LCUE resource buffer. Total
reserved up front as direct memory. This leaves roughly 384 MB for the app and
video decoder in the `gde` category (768 MB total).

### 7.6 Workarounds for GPU and driver limitations

From `docs/ARCHITECTURE.md`:
- No runtime GLSL compiler on retail. Use swordfish shaders only.
- YUV-to-RGBA conversion on CPU with SSE2 (no YUV shader). ~4 ms per 1080p
  frame.
- Texture row width must be padded to a multiple of 32.
- Translucent text pre-blended toward backdrop.
- `eglSwapBuffers` blocks with vsync; disable vsync and cap fps manually.
- Piglet reserves direct memory up front; sample values (250+512 MB) leave none
  for the video decoder.

### 7.7 GNM module loading and sceGnmSubmitDone

File: `src/platform/platform_ps4.cpp` (`load_gnm_driver`,
`gnm_suspend_check`, `present`).

Stremio's observation (from ARCHITECTURE.md):
- AvPlayer's H.264 decoder (`libSceVdecSavc`) needs `libSceGnmDriver`.
- Once that is loaded, the system will not suspend or close the app until
  `sceGnmSubmitDone` is called. Crash code:
  `CPU_FAULT_SUBMITDONE_TIMEOUT_IN_SUSPEND_ASYNC`.
- Calling `sceGnmSubmitDone` every frame stalls the GPU (it makes the kernel
  wait for the GPU to go idle).
- The app only calls it while the system UI covers the app.

Implementation details:
- `load_gnm_driver()` tries the sandbox path first, then
  `/system/common/lib/libSceGnmDriver.sprx`.
- `g_gnm_loaded` flag tracks whether it loaded.
- `gnm_suspend_check()` runs about 10 times per second (every 6 frames). It
  calls `sceSystemServiceGetStatus` to read `system_ui_overlaid` and
  `in_background`. When the app is away (UI overlaid or background), it calls
  `sceGnmSubmitDone()`. When the app returns, it stops calling it.
- `present()` calls `gnm_suspend_check()` after `eglSwapBuffers`.

Implication for Stage D: our Stage D does not load `libSceGnmDriver` explicitly
and does not use this suspend-check pattern. Stage D uses native GNM directly.
The sync failure in Stage D is about the EOP label not updating, not about
suspend timeouts. `sceGnmSubmitDone` timing is therefore unlikely to be the root
cause of the sync failure. However, if Stage D later loads `libSceGnmDriver`
(for example, for video decode), the suspend-check pattern must be adopted.

### 7.8 Video: FFmpeg path

File: `src/video/video_ffmpeg.cpp`, `src/video/nv12.h`.

- FFmpeg 7.1, LGPL, static, only parts the app uses.
- Software decoding on 5 threads.
- Codecs: MKV/MP4/TS, H.264, HEVC including 10-bit, VP9, AV1; audio AAC/AC3/
  E-AC3/DTS/TrueHD/Opus.
- Audio output queue is the master clock.
- Embedded subtitles (text and PGS/DVD images) and audio-track switching.
- Reads stream through a `ByteSource`: `RangeReader` for HTTP (Range requests in
  1 MB blocks over 4 parallel connections, up to 24 MB ahead, redirects resolved
  once) or `TorrentStream` for magnet links.
- Audio: `sceAudioOut`, 48 kHz, s16 stereo, grain 1024, on a dedicated thread.
- YUV-to-RGBA conversion on CPU with SSE2: ~4 ms per 1080p frame on PS4.
  NV12, I420, and 10-bit planar (P10) supported. Rows padded to 32 pixels.
- `MAX_WIDTH = 2560` (wider frames scaled down).
- `MAX_FRAMES = 6` queued frames.
- `THREAD_STACK = 1 MB` for decode thread.

### 7.9 Video: AvPlayer path

File: `src/video/video_avplayer.cpp`, `src/video/avplayer_api.h`.

- PS4 hardware decoder, MP4/H.264 only.
- System module: `ORBIS_SYSMODULE_AV_PLAYER`.
- Needs `libSceGnmDriver` (loaded in `init_once()`).
- Needs `libSceVdecSavc` (H.264 pixel reconstruction).
- File replacement callbacks (open/read/close/size) answered on an I/O thread
  with 1 MB stack, from a `ByteSource` (RangeReader or TorrentStream).
- AvPlayer reads through callbacks because `AddSource(https URL)` fails.
- `AddSource` accepts a URL with a `.mp4` suffix (name only reaches `fr_open`,
  which ignores it).
- Decoded video is NV12: pitch = align64(width), height = align16, UV plane
  right after the aligned height. No YUV shader, so conversion to RGBA on CPU
  thread.
- 2 output video frame buffers (`numOutputVideoFrameBuffers = 2`).
- `autoStart = 1`; first event is PLAY (no READY); STOP at end.
- Memory: decoder output (texture) memory must be direct memory (WB_ONION, CPU
  cached). General decoder memory: heap for blocks < 256 KB, direct memory for
  larger, with fallback to direct on heap failure. Returning NULL likely crashes
  AvPlayer.
- Audio: `sceAudioOut`, 48 kHz, s16 stereo, grain 1024, on a dedicated thread
  feeding `sceAudioOutOutput` (blocks for one grain).
- `MAX_FRAME_W = 1920`, `MAX_FRAME_H = 1088`. Larger videos refused.
- `FRAME_BYTES = 1920 * 1088 * 4`.
- `OPEN_TIMEOUT = 45` seconds without first PLAY event.
- Limitations: MKV not supported (detected by magic bytes, fails fast). HLS
  not supported. Only MP4/H.264. Larger videos refused.
- Tiny stacks in AvPlayer callbacks: no logging or allocation there.

### 7.10 Audio

- FFmpeg path: `sceAudioOut`, 48 kHz, s16 stereo, grain 1024. Audio output
  queue is the master clock for A/V sync.
- AvPlayer path: same `sceAudioOut` parameters, grain 1024, on dedicated thread.
- Module: `ORBIS_SYSMODULE_INTERNAL_AUDIOOUT`. `sceAudioOutInit` must be called
  after module load (crashes otherwise).
- `sceAudioOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM, ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0, GRAIN, RATE, ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO)`.

### 7.11 Fonts, text shaping, and Persian/RTL

Files: `src/render/font.h`, `src/render/font.cpp`, `src/render/bidi.cpp`,
`src/render/bidi.h`.

- FreeType rasterizes glyphs on demand into a 1024x1024 atlas texture (white,
  alpha = coverage). Drawn with `fpAlphaColor` shader.
- HarfBuzz shapes text. One face per file, shared by sizes.
- Fallback fonts: Noto (Arabic, Hebrew, Indic, Thai, CJK, etc.). Characters
  missing from the primary font come from fallbacks.
- Fast path: one glyph per character for text the primary font covers.
- Shaped path: HarfBuzz + bidi for text needing fallbacks.
- Atlas cleared and refilled when full (thousands of CJK glyphs over a film).
- FreeType allocates from the app's heap (not the system library's own) because
  the CJK fallback alone takes megabytes.
- Noto fonts are converted to TrueType outlines and stripped of unreachable
  glyphs by `tools/otf2ttf.py` because PS4's FreeType (2.5.1) cannot render CFF
  fonts nor open a TrueType font of 65535 glyphs.
- Bidirectional text: `bidi.cpp` handles display order.
- Persian subtitles: Stremio ships `NotoSansArabic-SemiBold.ttf` and
  `NotoSansHebrew-SemiBold.ttf`. HarfBuzz shapes Arabic script. RTL layout via
  bidi.

### 7.12 Networking

Files: `src/net/http_ps4.cpp`, `src/net/range_reader.cpp`, `src/net/urls.cpp`.

- HTTP on PS4 via `libSceHttp` (not libcurl). Desktop uses libcurl.
- Non-blocking sockets: `fcntl(O_NONBLOCK)` does nothing. Use
  `setsockopt(SOL_SOCKET, 0x1200 /* SO_NBIO */)` only.
- DNS: `getaddrinfo` fails. Use `sceNetResolverStartNtoa` with a pool from
  `sceNetPoolCreate`. Max 256 sockets per process.
- HTTP runs on threads with 1 MB stacks (`INSUFFICIENT_STACKSIZE` otherwise).
- RangeReader: 4 parallel connections, 1 MB blocks, up to 24 MB ahead,
  redirects resolved once.
- Network safety: redirects to another origin drop `Authorization`, `Cookie`,
  `Proxy-Authorization` headers. Responses capped at 32 MB, images at 16 MB.
  Images larger than 8192 px on a side or 4096x4096 total refused.

### 7.13 Components worth reusing in KodiPS4

From Stremio-PS4 (license: GPL-3.0; see section 13):
- Platform layer (`platform_ps4.cpp`): Piglet/EGL init, pad, logging, file I/O.
  Reusable if KodiPS4 adopts Piglet.
- Renderer (`renderer.cpp`): 2D renderer on swordfish shaders. Reusable for UI
  if Piglet is adopted.
- Font system (`font.cpp`, `bidi.cpp`): FreeType + HarfBuzz + Noto fallback +
  bidi. Directly reusable for Kodi subtitles and UI text.
- Video players (`video_ffmpeg.cpp`, `video_avplayer.cpp`): FFmpeg software
  decode + AvPlayer hardware decode. Directly reusable for Kodi video playback.
- Network (`http_ps4.cpp`, `range_reader.cpp`): `libSceHttp` backend and
  parallel range reader. Reusable for Kodi HTTP file access.
- NV12 conversion (`nv12.h`): SSE2 YUV->RGBA. Reusable for video frame
  presentation.

## 8. GNM synchronization findings

### 8.1 Our Stage D sequence

See section 5.1.

### 8.2 freegnm-examples/triangle sequence

See section 5.3. Uses unbounded spin, `displayctx` for VideoOut, same EOP
parameters.

### 8.3 Stremio's GNM usage

Stremio does not submit GNM command buffers for rendering. It loads
`libSceGnmDriver` only for AvPlayer's H.264 decoder and calls
`sceGnmSubmitDone` for suspend avoidance (see 7.7). Stremio's rendering uses
Piglet/EGL, not GNM. Therefore Stremio does not exercise the GNM submit/EOP
path that Stage D uses.

Conclusion: Stremio's `sceGnmSubmitDone` usage is not directly comparable to
Stage D's command submission and EOP synchronization. It addresses a different
problem (suspend timeout avoidance, not GPU completion signaling).

### 8.4 Comparison table

| Mechanism | Stage D (KodiPS4) | freegnm-examples/triangle | Stremio-PS4 |
|---|---|---|---|
| GNM command submission | `sceGnmSubmitCommandBuffers` (returns 0) | Same | Not used for rendering |
| EOP event | `GNM_CACHE_FLUSH_TS`, label, `GNM_DATA_SEL_SEND_DATA64`, value 1 | Same | N/A |
| Sync wait | Bounded 5 s poll on WC label | Unbounded spin on WC label | N/A |
| `sceGnmSubmitDone` | After presentation | After flip | Only when system UI covers app |
| libSceGnmDriver | Implicit via OpenOrbis | Included via `<orbis/GnmDriver.h>` | Explicitly loaded for AvPlayer |
| VideoOut | Manual register/unregister | `displayctx_setrts` | Piglet (EGL surface) |
| Firmware tested | 6.72 (sync fails) | Unspecified (GoldHEN) | 11.02 |

### 8.5 Stage D failure hypotheses

Each hypothesis is labeled. None is confirmed.

H1. Incorrect EOP command parameters.
- Evidence: Stage D uses the same parameters as freegnm-examples/triangle
  (`GNM_CACHE_FLUSH_TS`, `GNM_DATA_SEL_SEND_DATA64`, value 1). The reference
  reportedly works. So this is unlikely but unproven for firmware 6.72.
- Status: Hypothesis (low likelihood).

H2. Incorrect event or cache-flush configuration.
- Evidence: `GNM_CACHE_FLUSH_TS` requests a cache flush with timestamp. Firmware
  6.72 may require a different flush mode. No direct evidence.
- Status: Hypothesis.

H3. Incorrect label address or memory visibility.
- Evidence: label is in WC garlic memory. CPU reads of WC memory may not reflect
  GPU writes promptly. Reference uses the same allocator and WC policy and
  reportedly works on its firmware.
- Status: Hypothesis (medium likelihood).

H4. Missing synchronization or submission steps.
- Evidence: reference uses `displayctx_setrts` and `displayctx_flip`; we use
  manual VideoOut registration. The manual sequence may differ in buffer index
  handling. Also reference calls `sceGnmSubmitDone` after flip; we call it
  after presentation.
- Status: Hypothesis.

H5. Invalid assumption about sceGnmSubmitDone.
- Evidence: Stremio shows `sceGnmSubmitDone` is needed to avoid suspend timeout
  after loading GnmDriver, and calling it every frame stalls the GPU. But Stage D
  does not load GnmDriver explicitly and does not use it for rendering. The sync
  failure is about the EOP label, not suspend. So this is unlikely to be the
  root cause.
- Status: Hypothesis (low likelihood).

H6. Firmware-specific behavior.
- Evidence: reference examples do not state a firmware range; Stremio tested on
  11.02; OpenGNM validated on 9.00. No project confirms the GNM submit/EOP
  sequence on 6.72. The user's console is 6.72.
- Status: Hypothesis (medium likelihood).

Recommended next isolation step (deferred to implementation phase): submit a
minimal command buffer (EOP only, then clear only) on the user's console to
determine whether the GPU reaches the EOP at all.

## 9. Piglet versus Mesa/Zink/RADV

### 9.1 Piglet (Stremio-PS4 approach)

- Graphics API: OpenGL ES 2.0 via EGL.
- Shaders: precompiled "swordfish" (3 programs). No runtime GLSL.
- Category: `gde` (system app, ~768 MB).
- Memory: 128 + 256 MB reserved up front by Piglet.
- Proven: Stremio-PS4 on FW 11.02 (EGL init + rendering).
- YUV conversion: CPU with SSE2 (~4 ms/frame).
- Build complexity: medium (OpenOrbis + system modules).
- Licensing: Piglet is a system library (not redistributed). GPL-compatible.

Limitations:
- Only 3 shader programs. Cannot run Kodi's 37 GLSL shader files.
- No runtime shader compilation. Cannot compile Kodi's define-based variants.
- Less memory (768 MB).
- Unverified on 6.72 for full rendering.

### 9.2 Mesa/Zink/RADV (love-ps4 approach)

- Graphics API: OpenGL 4.6 Core (via Mesa zink on RADV).
- Shaders: full runtime GLSL compilation, with shader cache on disk
  (`/data/love/cache`).
- Category: `gd` (game app, ~4.5 GB) (no Piglet needed).
- Memory: Mesa uses significant memory but fits in 4.5 GB.
- Proven: love-ps4 on real hardware (Gen1Recomp runs end to end).
- YUV conversion: can use GL shaders (faster than CPU).
- Build complexity: very high (orbis-sdk bundle, pinned third-party trees,
  large build).
- Licensing: Mesa MIT/Apache-2.0, OpenAL LGPL-2.1+ (relink obligation), SDL2
  zlib, FreeType FTL, ogg/vorbis BSD-3, zlib zlib, LuaJIT MIT, OpenOrbis
  toolchain GPL-3.0 in repo.

Advantages:
- Full GLSL compiler. Can compile Kodi's shaders as-is.
- Desktop GL API. Kodi has an OpenGL renderer.
- More memory (4.5 GB).
- Proven on real hardware.

Limitations:
- Very large dependency and build complexity.
- OpenAL LGPL relink obligation (must ship source + build recipe).
- Unverified on 6.72 specifically.
- Mesa shader cache on disk (needs `/data` writable).

### 9.3 Comparison summary

| Criterion | Piglet | Mesa/Zink/RADV |
|---|---|---|
| Graphics API | GLES 2.0 | OpenGL 4.6 Core |
| Runtime GLSL | No | Yes |
| Kodi shader compatibility | No (only 3 programs) | Yes (full compiler) |
| Memory category | gde (768 MB) | gd (4.5 GB) |
| Build complexity | Medium | Very high |
| Proven on hardware | Yes (FW 11.02) | Yes (real hardware) |
| Verified on 6.72 | No | No |
| YUV conversion | CPU (SSE2, ~4 ms) | GPU shader (faster) |
| Licensing burden | Low | Medium (OpenAL relink) |

Conclusion: Mesa/Zink/RADV is the better fit for Kodi's rendering needs (full
GLSL, more memory). Piglet is simpler but cannot run Kodi's shaders. The
choice between them depends on whether the build complexity and 6.72
compatibility can be managed.

## 10. Runtime shader compilation analysis

### 10.1 Sony Shacc (libSceShaccVSH.sprx)

- What it is: Sony's runtime GLSL shader compiler, provided as a system module.
- Where it exists: devkit firmware. Absent on retail firmware.
- Effect: Piglet's `glCompileShader` calls into Shacc. On retail, this fails
  with "Shader compiler not supported!".
- Used by: no retail homebrew (cannot redistribute it; proprietary).
- Conclusion: not available for our use on retail consoles.

### 10.2 Piglet's precompiled swordfish shaders

- What it is: three precompiled system shaders (vpBasic, fpSolidColor,
  fpAlphaTexture, fpAlphaColor) shipped with the console firmware.
- Where it exists: all firmware with Piglet.
- Effect: no runtime compilation; only 3 programs available.
- Used by: Stremio-PS4 (rendering rectangles, images, text masks).
- Conclusion: works on retail, but very limited. Cannot run Kodi's shaders.

### 10.3 Mesa-based stacks (LÖVE for PS4)

- What it is: full Mesa graphics stack (Zink/Vulkan driver on RADV) with
  runtime GLSL compilation and shader cache on disk.
- Where it exists: bundled with the app (orbis-sdk bundle). Not a system
  library.
- Effect: full GLSL compiler at runtime. Shaders cached in `/data/love/cache`.
- Used by: love-ps4 (proven on real hardware, Gen1Recomp runs end to end).
- Conclusion: proven on real hardware. Heavy dependency. Requires bundling Mesa.

### 10.4 PSBC-generated native GNM shader binaries

- What it is: PC-side compilation pipeline (GLSL -> SPIR-V via glslang ->
  `.sb` via opengnm-psbc). Binaries shipped with the app.
- Where it exists: build-time tool. No runtime compilation.
- Effect: precompiled `.sb` files loaded at runtime from `/app0/assets/misc/`.
- Used by: Stage D (KodiPS4), freegnm-examples.
- Conclusion: works at build time. Sync unverified on 6.72. No runtime
  flexibility (all shaders must be precompiled with all define combinations).

### 10.5 Summary: which approaches are demonstrated in public projects

| Approach | Demonstrated by | On retail? | Runtime? |
|---|---|---|---|
| Sony Shacc | Devkit only | No | Yes |
| Swordfish (Piglet) | Stremio-PS4 | Yes | No |
| Mesa/Zink/RADV | love-ps4 | Yes (bundled) | Yes |
| PSBC-generated .sb | Stage D, freegnm | Yes (bundled) | No |

## 11. Firmware compatibility matrix

| Project | Firmware evidence | 6.72 status |
|---|---|---|
| Stage B (KodiPS4) | User's console, 6.72 | Confirmed |
| Stage C (KodiPS4) | User's console, 6.72 (EGL init only) | EGL init confirmed; GPU render unverified |
| Stage D (KodiPS4) | User's console, 6.72 (sync fails) | Sync fails; root cause unproven |
| Stremio-PS4 | FW 11.02 (header comment) | Unverified on 6.72 |
| love-ps4 | GoldHEN; no narrow range; Gen1Recomp on real HW | Unverified on 6.72 |
| SRB2-PS4 | 4.74-11.00 (changelog) | Unverified on 6.72 |
| PS4 Player (Lapy) | 5.00-11.00 | Unverified on 6.72 |
| PS4-OpenOrbis-Mono | 6.72 and 9.00 | Confirmed on 6.72 |
| OpenGNM / opengnm-psbc | 9.00 | Unverified on 6.72 |
| freegnm-examples | GoldHEN; no specific range | Unverified on 6.72 |
| PS4GL_GNM | PS4 Pro only | Unverified on 6.72 and base PS4 |
| AJ-GeforceNow-PS4 | Not stated precisely | Unverified on 6.72 |

Rule: no project tested on 11.02 or 13.02 is automatically compatible with 6.72.
Direct evidence on 6.72 exists only for Stage B, Stage C (EGL init), Stage D
(sync fails), and PS4-OpenOrbis-Mono.

## 12. Kodi architecture reassessment

### 12.1 Four realistic paths

Path 1: Native OpenOrbis platform backend + Piglet renderer.
- Graphics: GLES2 via Piglet, swordfish shaders only (3 programs). Cannot run
  Kodi's 37 GLSL shaders.
- Text/RTL: FreeType + HarfBuzz + Noto (proven in Stremio). Good.
- Audio: sceAudioOut (proven). Good.
- Video: FFmpeg software decode (proven) + AvPlayer (MP4/H.264 only). Good.
- Storage: POSIX filesystem via OpenOrbis. Good.
- Networking: libSceHttp (proven). Good.
- Memory: gde (768 MB). Piglet reserves 128+256 MB. Tight for Kodi
  (300-600 MB desktop). Risk.
- FW 6.72: Piglet availability unverified for full rendering.
- Build complexity: medium.
- Licensing: low burden.
- Kodi integration: would require replacing Kodi's entire renderer (swordfish
  has only 3 programs). Not feasible for full Kodi.

Path 2: Native OpenOrbis platform backend + Mesa/Zink/RADV.
- Graphics: OpenGL 4.6 Core, full runtime GLSL. Matches Kodi's OpenGL renderer.
- Text/RTL: FreeType/HarfBuzz (available via Mesa deps). Good.
- Audio: OpenAL Soft over sceAudioOut (proven in love-ps4). Good.
- Video: FFmpeg software decode (proven). Good.
- Storage: POSIX filesystem via OpenOrbis. Good.
- Networking: libSceHttp or libcurl (needs PS4 port). Good.
- Memory: gd (4.5 GB). Enough for Mesa + Kodi.
- FW 6.72: unverified (love-ps4 requires GoldHEN, no firmware range).
- Build complexity: very high.
- Licensing: medium (OpenAL relink, Mesa MIT/Apache-2.0, OpenOrbis GPL-3.0).
- Kodi integration: closest match. Reuse CRenderSystemGL. Feasible.

Path 3: Native GNM renderer.
- Graphics: raw GNM, precompiled .sb via PSBC. Full control, gd (4.5 GB).
- Sync: unverified on 6.72.
- Text/RTL: must build text rendering on GNM (Stremio-style atlas). Effort.
- Audio: sceAudioOut. Good.
- Video: FFmpeg + VideoOut. Good.
- Memory: gd. Good.
- FW 6.72: unverified sync.
- Build complexity: very high (manual GNM command buffers, shader precompilation
  for all Kodi shaders with all define combinations).
- Kodi integration: would require rewriting Kodi's renderer entirely. Not
  recommended unless Mesa fails.

Path 4: Hybrid (proven platform components + rendering abstraction).
- Platform layer: OpenOrbis (VideoOut, input, audio, storage, networking) -
  proven in Stage B.
- Rendering: start with software/CPU renderer (Stage B proven) for diagnostics
  and UI. Then add Mesa renderer (love-ps4 proven) or Piglet (Stremio proven)
  or GNM (Stage D) once sync is solved.
- This matches the proven pattern in SRB2-PS4 (software renderer + SDL audio/input)
  and Stremio-PS4 (Piglet + precompiled shaders).

### 12.2 Kodi's platform abstraction: smallest integration point

From `docs/01-kodi-architecture.md`, Kodi talks to the OS through five
interfaces. A PS4 port must implement:

1. `CPlatform` (`xbmc/platform/Platform.h`): startup stages, service
   registration, temp paths, locale, power management.
2. `CWinSystemBase` (`xbmc/windowing/WinSystem.h`): create/destroy window,
   resolutions, refresh rates, vsync, input hookup, screen saver.
3. `CRenderSystemBase` (`xbmc/rendering/RenderSystem.h`): shader compile,
   textures, clipping, present, screenshot.
4. Audio sink (`xbmc/cores/AudioEngine/Sinks/`): one `IAESink` implementation
   (open, add packets, drain, latency).
5. Video decoder + renderer (`xbmc/cores/VideoPlayer/`): `CDVDVideoCodec`
   (decode) and `CBaseRenderer` (YUV to RGB, overlay).

Registration is explicit in `CPlatform::InitStageOne()` and in the window
system's `InitWindowSystem()`.

Smallest realistic integration point for a PS4 platform backend:
- New directory `xbmc/platform/ps4/` with `CPlatformPS4`, `CWinSystemPS4`.
- If using Mesa: reuse `CRenderSystemGL` (Kodi has a GL renderer). No new
  render system needed.
- Audio sink: new `IAESinkPS4` using `sceAudioOut` or OpenAL.
- Video decoder: reuse `CDVDVideoCodecFFmpeg` (already cross-platform).
- Video renderer: reuse `CBaseRenderer` with GL (YUV2RGB shader compiles via
  Mesa).
- Filesystem: reuse POSIX `IFile` (OpenOrbis provides POSIX).
- Network: reuse `HTTPFile` (libcurl) if libcurl is ported to PS4, or
  implement a PS4 HTTP backend using `libSceHttp` (as Stremio does).
- Add `CORE_SYSTEM_NAME=ps4` and the four CMake directories.
- Add a `ps4` target to `tools/depends` or use a separate CMake toolchain.

### 12.3 Revised recommendation

Adopt Path 4 (hybrid) with Path 2 (Mesa) as the target renderer, because:
- Kodi has an OpenGL renderer; Mesa provides OpenGL on PS4.
- Runtime GLSL means Kodi's shaders compile as-is (with possible ES-to-GL
  adjustments).
- gd category gives 4.5 GB, enough for Mesa + Kodi.
- Proven on real hardware by love-ps4.

Fallback: if Mesa fails on 6.72, fall back to Piglet (limited UI only) or
software renderer.

Do not propose rewriting all of Kodi. The evidence supports reusing Kodi's
existing GL renderer with a Mesa backend and an OpenOrbis platform layer.

## 13. Licensing

### 13.1 Kodi

- License: GPL-2.0-or-later (`LICENSE.md` and `LICENSES/GPL-2.0-or-later`
  upstream). See `docs/06-licensing.md`.
- Combined work with PS4 dependencies (OpenOrbis toolchain GPL-3.0, OpenSSL
  Apache-2.0, OpenAL LGPL-2.1+) becomes GPL-3.0-or-later. This is allowed
  because Kodi grants "or later".

### 13.2 Stremio-PS4 (GPL-3.0)

- Stremio-PS4 is GPL-3.0. Copying its code into Kodi (GPL-2.0-or-later) is
  compatible through the "or later" grant (combined work becomes GPLv3).
- Must respect GPL-3.0 obligations: attribution, source availability, same
  license for derivative work.
- Stremio itself ports stremio-core (MIT) and uses FFmpeg (LGPL-2.1). Those
  obligations carry through.
- Recommendation: treat Stremio as a reference and port patterns, not as a
  code drop. If copying substantial code, include attribution and ensure
  source is available.

### 13.3 love-ps4 and its components

| Component | License | Obligation |
|---|---|---|
| love-ps4 port code | zlib | Notice |
| LÖVE 11.5 | zlib and similar | Notice; mark modifications |
| LuaJIT 2.1 | MIT | Notice |
| openal-soft 1.23.1 | LGPL-2.1+ | Statically linked: users must be able to relink. Ship complete source and build recipe. |
| SDL2 (orbis-ports) | zlib | Notice |
| FreeType | FTL | Notice and credit in documentation |
| libogg, libvorbis | BSD-3-Clause | Notice |
| zlib | zlib | None |
| Mesa (mesa-ps4), Khronos headers | MIT, Apache-2.0 | Notice |
| musl (OpenOrbis fork), orbis-compat | MIT | Notice |
| LLVM libc++/libc++abi/libunwind/compiler-rt 11 | Apache-2.0 with LLVM exception | Notice |
| OpenOrbis toolchain (crt, stubs, libc.prx, libSceFios2.prx) | GPL-3.0 in its repository | Applies to all PS4 homebrew built with it |

### 13.4 OpenGNM and freegnm-examples

- License: MIT.
- Can be reused with attribution (copyright notice).
- Stage D already ports from freegnm-examples.

### 13.5 opengnm-psbc

- License: MIT.
- Can be reused with attribution.
- Already used for shader compilation.

### 13.6 Summary of licensing concerns

- Any PS4 homebrew built with OpenOrbis is effectively GPLv3 (toolchain repo is
  GPL-3.0). Kodi is GPL-2.0-or-later, so this is compatible.
- If using Mesa: OpenAL LGPL-2.1+ requires relink capability. Ship source and
  build scripts.
- If reusing Stremio code: respect GPL-3.0 attribution and source availability.
- If reusing OpenGNM/freegnm code: include MIT copyright notice.
- Always ship GLSL inputs (preferred form) alongside compiled shader binaries
  (GPL §3).

## 14. Comparison: our implementation vs. proven implementations

| Area | Our current approach | Proven projects' approach | Key differences / gaps |
|---|---|---|---|
| VideoOut | Raw `sceVideoOut*` with CPU buffers (Stage B) and GNM target (Stage D) | Same raw API (SRB2, AJ) or `displayctx` helpers (freegnm) | Our manual register/unregister sequence is a candidate for the Stage D presentation issue. |
| GPU memory | Garlic allocator, 64 MiB, WC | Same pattern in freegnm | Consistent. |
| Render target | `initcolortarget` via GPA + GNM | Same in freegnm | Consistent. |
| Shader loading | `.sb` files loaded from `/app0/assets/misc/` | Same in freegnm; swordfish modules in Stremio | Consistent for GNM. |
| Pipeline | Manual GNM commands | Same in freegnm | Consistent. |
| Command submission | `sceGnmSubmitCommandBuffers` with captured return | Same in freegnm | Consistent. |
| GPU sync | Bounded 5 s wait on WC label | Unbounded spin in freegnm | Our timeout exposed the failure; reference's unbounded spin would hang. Firmware/coherency risk. |
| Presentation | Manual flip + `sceGnmSubmitDone` | `displayctx_flip` in freegnm | Our manual path may differ in buffer index handling. |
| Input | `scePad*` (Stage C/GNM) | Same in Stremio, SRB2, freegnm | Consistent. |
| Audio | Not implemented | SDL2/sceAudioOut (SRB2, love-ps4), openal-soft | Missing; must be added. |
| Textures/images | Not implemented | FreeType + atlas (Stremio), SDL (SRB2) | Missing; must be added. |
| Text rendering | Not implemented | FreeType + HarfBuzz + Noto (Stremio) | Missing; must be added. |
| Graphics API level | Raw GNM (Stage D) or Piglet GLES2 (Stage C) | GNM, Piglet, Mesa, PS4GL_GNM, software | Multiple viable paths. |
| Networking | Not implemented | libSceHttp (Stremio), libcurl (desktop) | Missing; must be added. |
| Video decode | Not implemented | FFmpeg + VideoOut (AJ, Stremio) | Missing; must be added. |

## 15. Phased Kodi implementation roadmap (revised)

### Milestone 1 - Stable native application lifecycle

- Prerequisites: OpenOrbis toolchain, `gd` packaging.
- References: Stage B, SRB2-PS4.
- Files: `app/src/stage_b.c`, `app/Makefile`.
- Acceptance: app starts, logs, exits cleanly to home screen.
- Prove on console: launch and exit without crash.

### Milestone 2 - Reliable graphics initialization and synchronization

- Prerequisites: Stage D sync fix (or Mesa integration).
- References: freegnm-examples/triangle, Stage D, love-ps4.
- Files: `app/src/stage_gnm.c`, `app/src/misc.c`, `app/src/memalloc.c`.
- Acceptance: triangle renders and stays visible; sync no longer times out.
- Prove on console: checkpoint 10 passes; frames present.

### Milestone 3 - Reusable 2D renderer

- Prerequisites: Milestone 2 (or Mesa integration).
- References: Stremio-PS4 (renderer), freegnm.
- Files: new renderer module.
- Acceptance: draw rectangles, images, and text via GNM or Mesa.
- Prove on console: 2D scene renders at stable frame rate.

### Milestone 4 - Text rendering and Unicode support

- Prerequisites: Milestone 3.
- References: Stremio-PS4 (FreeType glyph atlas, HarfBuzz, bidi).
- Files: font module, text atlas.
- Acceptance: render Latin and Persian text with RTL layout.
- Prove on console: Persian/RTL text visible and correct.

### Milestone 5 - Texture and image rendering

- Prerequisites: Milestone 3.
- References: Stremio-PS4 (image loading, texture alignment).
- Files: texture loader.
- Acceptance: load and display PNG/JPEG textures with proper alignment (32-px rows).
- Prove on console: image displays correctly.

### Milestone 6 - Controller navigation and UI interaction

- Prerequisites: Milestone 3.
- References: Stage C (scePad), Stremio-PS4.
- Files: input module.
- Acceptance: navigate a menu with DualShock 4.
- Prove on console: all buttons mapped and responsive.

### Milestone 7 - Audio output

- Prerequisites: platform layer.
- References: SRB2-PS4 (SDL2 audio), love-ps4 (openal-soft), Stremio-PS4
  (sceAudioOut).
- Files: audio module using `sceAudioOut` or OpenAL.
- Acceptance: play a WAV/OGG file.
- Prove on console: audio audible, no crackling.

### Milestone 8 - Video decoding and playback

- Prerequisites: Milestone 7, VideoOut.
- References: AJ-GeforceNow-PS4 (FFmpeg + VideoOut), Stremio-PS4
  (FFmpeg + AvPlayer).
- Files: video decoder module.
- Acceptance: decode and present an MP4 file (software via FFmpeg).
- Prove on console: video plays smoothly.

### Milestone 9 - Subtitle rendering (Persian text and RTL)

- Prerequisites: Milestones 4 and 8.
- References: Stremio-PS4 (subtitle parsing, HarfBuzz, bidi).
- Files: subtitle module.
- Acceptance: render Persian subtitles over video with RTL.
- Prove on console: subtitles visible and correctly laid out.

### Milestone 10 - USB storage browsing

- Prerequisites: platform layer.
- References: PS4 Player, SRB2-PS4.
- Files: filesystem module.
- Acceptance: list and open files from USB.
- Prove on console: files listed and playable.

### Milestone 11 - Network file access

- Prerequisites: platform layer.
- References: Stremio-PS4 (libSceHttp, range reader).
- Files: network module.
- Acceptance: browse and read remote files.
- Prove on console: remote file accessible.

### Milestone 12 - HTTP playback and remote media sources

- Prerequisites: Milestones 8 and 11.
- References: Stremio-PS4, AJ-GeforceNow-PS4.
- Files: HTTP streaming module.
- Acceptance: play HTTP media stream.
- Prove on console: stream plays without stall.

### Milestone 13 - Kodi application integration

- Prerequisites: Milestones 1-12.
- References: Kodi upstream (not PS4-specific).
- Files: Kodi port layer (`xbmc/platform/ps4/`).
- Acceptance: Kodi UI launches and browses media.
- Prove on console: Kodi runs on PS4.

### Milestone 14 - Performance optimization and stability testing

- Prerequisites: Milestone 13.
- References: all.
- Files: profiling, optimization.
- Acceptance: stable playback for extended sessions.
- Prove on console: no crash over 30 minutes.

## 16. Main unresolved technical risks

1. Stage D GPU synchronization failure (label stays 9). Root cause unproven;
   firmware 6.72 compatibility of the GNM submit/EOP sequence is unverified.
2. Piglet availability and memory limits on firmware 6.72 for a `gde` build.
3. Mesa/Zink/RADV on firmware 6.72 unverified (love-ps4 requires GoldHEN, no
   firmware range).
4. No audio implementation yet; `sceAudioOut` or OpenAL path needs validation.
5. No video decode implementation yet; FFmpeg on PS4 needs validation.
6. Runtime shader compilation: Kodi's shaders require either Mesa (runtime) or
   PSBC precompilation (build-time, all define combinations). Both have
   trade-offs.
7. Persian text and RTL layout require FreeType + HarfBuzz + Noto fonts, not yet
   integrated.
8. Network and storage access need validation on firmware 6.72.
9. Texture alignment (32-px rows) must be handled for video frames.
10. OpenAL LGPL relink obligation if Mesa path is chosen.

## 17. Source references

Repository (KodiPS4):
- `app/Makefile`
- `app/src/main.c`
- `app/src/stage_b.c`
- `app/src/stage_gpu.c`
- `app/src/stage_gnm.c`
- `app/src/misc.c`, `app/src/misc.h`
- `app/src/memalloc.c`, `app/src/memalloc.h`
- `app/src/displayctx.c`, `app/src/displayctx.h`
- `app/assets/misc/tri.vert.sb`, `tri.frag.sb`, `clear.frag.sb`, `clear.frag.glsl`
- `docs/13-stage-d-psbc-build.md`

External (inspected):
- `/tmp/freegnm-examples/triangle/src/main.c` (commit `ffd055563e5b849ebef1b276ba29e730199670f8`)
- `/tmp/freegnm-examples/shared/src/misc.c`
- `/tmp/Stremio-PS4/src/platform/platform_ps4.cpp` (commit `6187b8d9eaf8513b2d820111e35620cabf8ddabd`)
- `/tmp/Stremio-PS4/docs/ARCHITECTURE.md`
- `/tmp/Stremio-PS4/BUILDING.md`
- `/tmp/Stremio-PS4/src/render/renderer.h`, `renderer.cpp`
- `/tmp/Stremio-PS4/src/render/font.h`, `font.cpp`
- `/tmp/Stremio-PS4/src/video/video_ffmpeg.cpp`
- `/tmp/Stremio-PS4/src/video/video_avplayer.cpp`
- `/tmp/Stremio-PS4/src/video/nv12.h`
- `/tmp/Stremio-PS4/src/net/range_reader.h`
- `/tmp/love-ps4/README.md` (commit `49a36cc40e4cf9c3bdcd6b78f9b6535fab98a5f0`)
- `/tmp/love-ps4/docs/release/THIRD_PARTY.md`
- `/tmp/love-ps4/love-ps4/CMakeLists.txt`
- `/tmp/PS4GL_GNM/README.md`, `src/ps4gl.cpp`

Kodi upstream (referenced, not inspected locally):
- `xbmc/platform/Platform.h`, `xbmc/windowing/WinSystem.h`,
  `xbmc/rendering/RenderSystem.h`
- `xbmc/guilib/Shader.cpp`
- `system/shaders/GLES/2.0/` (37 files)

## 18. Commit history (Stage D)

- `3457e16` - Stage D: isolated native GNM triangle proof-of-concept.
- `a347f40` - Stage D: verify checkpoints, bounded sync, CPU diagnostics.
- `f7bae62` - Stage D: add missing clear.frag.sb and meaningful checkpoint
  errors.

No application code was modified for this research document.