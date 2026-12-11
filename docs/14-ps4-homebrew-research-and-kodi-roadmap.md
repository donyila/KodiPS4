# PS4 Homebrew Research and Kodi Roadmap

Repository: `donyila/KodiPS4`
Branch: `freebuff/75ba26ef615539573c3c7a6d`
Document: `docs/14-ps4-homebrew-research-and-kodi-roadmap.md`

This document consolidates the knowledge gained from Main, Stage B, Stage C, and Stage D. It also records the investigation of the current Stage D synchronization failure and a source-backed comparison with existing open-source PS4 homebrew projects. No application code was changed for this research task.

## 1. Scope and constraints

- Work only on branch `freebuff/75ba26ef615539573c3c7a6d`.
- Main, Stage B, and Stage C remain untouched.
- Stage D TITLE_ID `KODI00004` and CONTENT_ID `IV0000-KODI00004_00-KODIGNMTEST00001` remain unchanged.
- The official root `icon.png` remains unchanged.
- No proprietary Sony files, firmware files, or restricted SDK binaries are added.
- No real hardware test was performed for this document beyond the user-provided console output.

## 2. Evidence labels used in this document

- **Confirmed on console**: observed on real PS4 hardware by the user.
- **Build-time validated**: verified by build, `readoelf`, `check_pkg.py`, or package extraction, but not on console.
- **Hypothesis**: not yet verified; stated as a candidate explanation.
- **Known limitation**: a constraint that is documented and not yet solved.

## 3. Knowledge consolidated from the repository

### 3.1 Main application

Confirmed facts:
- The native application is built with the OpenOrbis toolchain (`OO_PS4_TOOLCHAIN`).
- The build uses clang 18 and ld.lld 18.
- The application launches as a `gd` (game) category package.
- The package contains `eboot.bin`, `sce_module/libc.prx`, `sce_module/libSceFios2.prx`, `sce_sys/about/right.sprx`, `sce_sys/param.sfo`, and `sce_sys/icon0.png`.
- The official root `icon.png` is never modified; `sce_sys/icon0.png` is derived from it during the build.

Relevant files:
- `app/Makefile`
- `app/src/main.c`
- `icon.png`

### 3.2 Stage B — native VideoOut diagnostic

Confirmed on console:
- Stage B starts, writes to `/dev/klog`, opens `libSceVideoOut`, allocates direct memory, maps it, registers two 1920x1080 buffers, draws a test image with the CPU, and flips frames for about 20 seconds.
- This proves that native application startup, VideoOut, direct memory, buffer registration, CPU framebuffer drawing, and presentation work on the target firmware.

Relevant source files:
- `app/src/stage_b.c`
- `app/src/font8x8.h`

Relevant APIs:
- `sceVideoOutOpen`
- `sceKernelCreateEqueue`
- `sceVideoOutAddFlipEvent`
- `sceKernelAllocateDirectMemory`
- `sceKernelMapDirectMemory`
- `sceVideoOutSetBufferAttribute`
- `sceVideoOutRegisterBuffers`
- `sceVideoOutSetFlipRate`
- `sceVideoOutSubmitFlip`
- `sceVideoOutGetFlipStatus`
- `sceKernelWaitEqueue`

Build-time validated:
- Stage B package builds and passes `check_pkg.py`.

### 3.3 Stage C — Piglet / EGL / GLES

Confirmed on console:
- Stage C demonstrated a real GLES2 triangle on the actual PS4 using Piglet.
- The application loads `libScePigletv2VSH.sprx` and `libScePrecompiledShaders.sprx`.
- EGL initialization succeeds: `eglGetDisplay`, `eglInitialize`, `eglBindAPI(EGL_OPENGL_ES_API)`, `eglChooseConfig`, `eglCreateWindowSurface`, `eglCreateContext`, `eglMakeCurrent`.
- The application uses precompiled shader binaries ("swordfish" shaders) instead of runtime GLSL compilation.
- `eglSwapInterval(g_display, 0)` is used because `eglSwapBuffers` blocks forever on Piglet with vsync enabled.
- Controller input uses `scePadInit` and `scePadOpen`.

Known facts:
- Piglet provides OpenGL ES 2.0 on PS4.
- Piglet runs only in system-category applications (`gde`), which receive less memory (about 768 MiB) than game-category applications (`gd`, about 4.5 GiB).
- Retail consoles do not have a runtime GLSL shader compiler. Shaders must be precompiled.
- The precompiled shader module is loaded from the console's system libraries, not bundled with the application.

Relevant source files:
- `app/src/stage_gpu.c`
- `app/Makefile` (GPU target)

Relevant APIs:
- `sceKernelLoadStartModule`
- `scePigletSetConfigurationVSH`
- `eglGetDisplay`, `eglInitialize`, `eglBindAPI`, `eglChooseConfig`, `eglCreateWindowSurface`, `eglCreateContext`, `eglMakeCurrent`, `eglSwapBuffers`
- `scePadInit`, `scePadOpen`, `scePadReadState`

Unverified:
- Whether Piglet can be used in a `gd` package with reduced features.
- Whether Piglet is available on firmware 6.72 for all operations used by Stage C.

### 3.4 Stage D — GNM

#### 3.4.1 Reference projects

- OpenGNM: `https://github.com/PS4-OpenGNM/opengnm`
  - Clean-rewrite PS4 GNM library with `sceGnm*` / `sceGpa*` drop-in API compatibility.
  - License: MIT.
- freegnm-examples: `https://github.com/PS4-OpenGNM/freegnm-examples`
  - Contains the `triangle` example that Stage D was ported from.
  - Contains `shared/src/misc.c` with `initclearutility`, `loadvshader`, `loadpshader`, `clearcolortarget`, etc.
- opengnm-psbc: `https://github.com/PS4-OpenGNM/opengnm-psbc`
  - PSBC shader compiler. Commit pinned: `28697f007862427ebec54388ec972ce6e3545912`.
- opengnm-stack: `https://github.com/PS4-OpenGNM/opengnm-stack`
  - Umbrella repository tying together opengnm, freegnm-examples, opengnm-psbc, and vulkan-ps4.

#### 3.4.2 PSBC build procedure

Documented in `docs/13-stage-d-psbc-build.md`.

Host dependencies:
- Python 3.12.3, gcc/g++ 13.3.0, mako 1.4.3, PyYAML 6.0.4.
- meson 1.12.1 + ninja 1.13.2 (optional).
- glslang 16.7.0 (`glslangValidator`).

Missing Mesa files are regenerated with official vendored Python generators (Meson-equivalent). `config.mak` (gitignored) receives:
- `-D_POSIX_C_SOURCE=200809L`
- `-DBLAKE3_NO_SSE2 -DBLAKE3_NO_SSE41 -DBLAKE3_NO_AVX2 -DBLAKE3_NO_AVX512`

Build:
- `make -j4` produces `opengnm-psbc` and `libpsbc.a`.
- `OO_PS4_TOOLCHAIN=... make -f Makefile.orbis -j4` produces `libpsbc.orbis.a`.

Validation:
- `python3 tests/verify_sb.py` -> `ALL TESTS PASSED` (8 shader stages).

Shader compilation pipeline:
- `glslangValidator -V tri.vert.glsl -o tri.vert.spv`
- `glslangValidator -V tri.frag.glsl -o tri.frag.spv`
- `opengnm-psbc -s vertex -f tri.vert.spv -o tri.vert.sb`
- `opengnm-psbc -s fragment -f tri.frag.spv -o tri.frag.sb`

Result: `tri.vert.sb` (296 bytes), `tri.frag.sb` (248 bytes). Both have valid PSSL/GNM headers.

Clear shader:
- Source: `app/assets/misc/clear.frag.glsl`
- Generated: `glslangValidator -V clear.frag.glsl -o clear.frag.spv`, then `opengnm-psbc -s fragment -f clear.frag.spv -o clear.frag.sb` (248 bytes).
- Packaged at `/app0/assets/misc/clear.frag.sb`.

#### 3.4.3 Stage D source files

- `app/src/stage_gnm.c` — application, checkpoints, VideoOut, GNM sequence.
- `app/src/misc.c` — `initclearutility`, `clearcolortarget`, `loadvshader`, `loadpshader`, `loadpshaderwithcode`, `initcolortarget`, `initdepthtarget`, `setupviewport`.
- `app/src/memalloc.c` / `memalloc.h` — garlic memory allocator.
- `app/src/displayctx.c` / `displayctx.h` — display context helpers (used by reference; Stage D uses raw VideoOut).
- `app/assets/misc/tri.vert.sb`, `tri.frag.sb`, `clear.frag.sb` (and `clear.frag.glsl`).

#### 3.4.4 Memory configuration

- Allocator: `memalloc_init(64 * 1024 * 1024, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_RW | ORBIS_KERNEL_PROT_GPU_READ | ORBIS_KERNEL_PROT_GPU_WRITE, ORBIS_KERNEL_WC_GARLIC)`.
- The allocator does not allocate the 64 MiB block at init time. The first `memalloc_alloc` call triggers `sceKernelAllocateDirectMemory` and `sceKernelMapDirectMemory`.
- Render target, command buffer (64 KiB aligned, `GNM_INDIRECT_BUFFER_MAX_BYTESIZE`), and sync label (8 bytes) are allocated through `memalloc_alloc`.
- The sync label is a `uint64_t*` in garlic memory.

#### 3.4.5 Render target

- `initcolortarget` uses `gpaFindOptimalSurface`, `gnmCreateRenderTarget`, `gnmRtCalcByteSize`, then `memalloc_alloc` for the framebuffer, then `gnmRtSetBaseAddr`.
- Format: `GNM_FMT_R8G8B8A8_SRGB`. Resolution: 1920x1080.

#### 3.4.6 Command buffer

- `gnmCmdInit(cmdmem, cmdmemsize, NULL, NULL)` initializes the command buffer.
- The buffer contains: clear (embedded fullscreen VS + clear PS), `gnmDrawCmdWaitGraphicsWrite`, primitive setup, render target, viewport, vertex/fragment shaders, PS input usage, primitive type, draw, and EOP event.

#### 3.4.7 Pipeline

- Clear uses `GNM_EMBEDDED_VSH_FULLSCREEN` and `s_psclear` (loaded from `clear.frag.sb`).
- Triangle uses `tri.vert.sb` and `tri.frag.sb`.
- `gnmDrawCmdSetPrimitiveSetup`, `gnmDrawCmdSetRenderTarget`, `gnmDrawCmdSetRenderTargetMask`, `setupviewport`.

#### 3.4.8 GPU command submission

- `sceGnmSubmitCommandBuffers(1, (void *)&dcbaddr, &dcbsize, (void *)&ccbaddr, &ccbsize)`.
- Return value is captured and checked (0 = success).
- `sceGnmSubmitDone()` is called after presentation.

#### 3.4.9 GPU synchronization

- `*label = 9` before submission.
- `gnmDrawCmdEventWriteEop(&cmdbuf, GNM_CACHE_FLUSH_TS, (uint64_t)label, GNM_DATA_SEL_SEND_DATA64, 1)` writes 1 to the label on completion.
- A bounded wait polls `*label` with a 5-second timeout using `sceKernelGetProcessTimeCounter`.
- On timeout, the checkpoint reports `rc = *label` (the last observed value).

#### 3.4.10 Presentation

- Stage D does not use `displayctx`. It unregisters the CPU buffers, registers the GNM render target as a VideoOut buffer, calls `sceVideoOutSubmitFlip`, waits for the flip event, and calls `sceGnmSubmitDone`.

#### 3.4.11 Checkpoints

11 checkpoints, each reported on the CPU diagnostic screen and `/dev/klog` with prefix `stage-gnm:`:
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
- Cause: `clear.frag.sb` was missing from `app/assets/misc/` and from the package.
- `initclearutility()` called `loadpshader()` on a non-existent file; `readfile()` returned a negative `sceKernelOpen` error.
- The boolean `false` was converted to `0`, hiding the real error.
- Correction: generated `clear.frag.sb` via the documented PSBC pipeline and added it to the package. Changed `loadvshader`/`loadpshader`/`initclearutility` to return real error codes.
- Commit: `f7bae62`.

Failure B (open): checkpoint 10 (GPU completion/synchronization) fails on real PS4.
- User output: `[FAIL] 10. GPU completion/synchronization 0x00000009`.
- `0x00000009` is not an API error code. It is the value `9` written to `*label` before submission (`*label = 9;`). The checkpoint reports `*label` when the wait times out.
- This means the GPU never wrote `1` to the label. The command stream either did not execute the EOP event, or the CPU never observed the write.
- `sceGnmSubmitCommandBuffers` returned `0` (checkpoint 9 passed), so submission succeeded at the API level.
- Hypotheses (unverified):
  1. The EOP write targets a write-combined (WC) garlic address; the CPU poll may not observe the GPU write without a cache flush or fence.
  2. The GPU may have hung or rejected part of the command stream (clear with embedded VS + const buffer) before reaching the EOP.
  3. Firmware 6.72 may require a different submit/EOP sequence than the reference example (which was tested on a different firmware).
  4. The render target or command buffer address may not be correctly visible to the GPU.
- No code change has been made for this failure yet (research phase).

Build-time validated:
- The latest package builds, passes `readoelf` and `check_pkg.py`, and contains `clear.frag.sb` at `uroot/assets/misc/clear.frag.sb` (verified by extraction).
- Package SHA-256: `1615e167707b32b5685c496bd510df7d89c09dff3b85043616d13941ce082986`.
- Commit: `f7bae6264130cae1dc0844efd078905b724a0740`.

## 4. Stage D synchronization investigation (detailed)

### 4.1 Exact code path

File: `app/src/stage_gnm.c`, function `main()`.

Relevant sequence:
1. `*label = 9;`
2. `gnmDrawCmdEventWriteEop(&cmdbuf, GNM_CACHE_FLUSH_TS, (uint64_t)label, GNM_DATA_SEL_SEND_DATA64, 1);`
3. `sceGnmSubmitCommandBuffers(1, (void *)&dcbaddr, &dcbsize, (void *)&ccbaddr, &ccbsize);` returns `src`.
4. Checkpoint 9 records `src`.
5. Bounded wait:
   - `freq = sceKernelGetProcessTimeCounterFrequency();`
   - `start = sceKernelGetProcessTimeCounter();`
   - `timeout = freq * 5;`
   - `while (*label != 1) { if (counter - start > timeout) { timedout = 1; break; } }`
6. Checkpoint 10 records `syncok` and `timedout ? *label : 0`.

On the user's console, checkpoint 10 reported `0x00000009`, which means `timedout == 1` and `*label == 9`. The GPU never changed the label.

### 4.2 Is `0x00000009` an API error?

No. It is the application-defined initial value of the sync label. The `sceGnmSubmitCommandBuffers` call returned `0` (checkpoint 9). No API returned `9`.

### 4.3 Comparison with the reference example

File: `/tmp/freegnm-examples/triangle/src/main.c`.

The reference example uses the same pattern:
- `*label = 9;`
- `gnmDrawCmdEventWriteEop(... GNM_CACHE_FLUSH_TS ..., (uint64_t)label, GNM_DATA_SEL_SEND_DATA64, 1);`
- `sceGnmSubmitCommandBuffers(1, &dcbaddr, &dcbsize, &ccbaddr, &ccbsize);`
- `while (*label != 1) { continue; }` (unbounded)
- `sceGnmSubmitDone();`

Differences in our implementation:
- We use a bounded wait with a 5-second timeout (the reference uses an unbounded spin).
- We include a clear pass (embedded VS + clear PS + const buffer) before the triangle.
- We register the render target with VideoOut manually instead of using `displayctx_setrts`.
- We initialized VideoOut with CPU buffers first, then unregistered them to register the GNM target.

These differences are candidates but are not confirmed causes.

### 4.4 Memory and cache considerations

- The sync label is allocated from garlic memory with `memalloc_alloc(&garlicmem, sizeof(uint64_t), sizeof(uint64_t))`.
- The allocator uses `ORBIS_KERNEL_WC_GARLIC` (write-combined). WC memory is optimized for CPU writes and GPU reads.
- CPU reads of WC memory may not reflect GPU writes promptly without a memory fence or cache operation.
- The reference example uses the same allocator and the same WC policy and reportedly works, so this alone is not a confirmed cause.
- Hypothesis: on firmware 6.72, an explicit cache invalidate or fence may be needed after the GPU write.

### 4.5 Command submission correctness

- `sceGnmSubmitCommandBuffers` takes `void* dcbaddrs[]` and `uint32_t* dcbbytesizes`. We pass `(void *)&dcbaddr` (address of a single pointer) and `&dcbsize`. This matches the reference example.
- The return value is `0` on the user's console, so the API accepted the submission.
- Whether the GPU actually executed the command buffer cannot be determined from the API return value alone.

### 4.6 Conclusion for this phase

The exact mechanism is not yet proven. The most likely candidates are:
1. The GPU did not reach the EOP event (command stream hang or rejection before it).
2. The CPU did not observe the GPU's write due to WC memory coherency.

This requires further source comparison and possibly a minimal test that submits a trivial command buffer (clear only, or EOP only) to isolate the failure. That work is deferred to the implementation phase.

## 5. Open-source PS4 homebrew projects inspected

### 5.1 PS4-OpenGNM / freegnm-examples / opengnm-psbc / opengnm-stack

- URLs: `https://github.com/PS4-OpenGNM/opengnm`, `https://github.com/PS4-OpenGNM/freegnm-examples`, `https://github.com/PS4-OpenGNM/opengnm-psbc`, `https://github.com/PS4-OpenGNM/opengnm-stack`
- License: MIT.
- Inspected source: `freegnm-examples/triangle/src/main.c`, `shared/src/misc.c`, `shared/src/displayctx.c`, `shared/src/memalloc.c`, `Makefile`.
- Findings:
  - Native GNM triangle with clear pass, triangle draw, EOP sync, flip, and `sceGnmSubmitDone`.
  - Precompiled shaders (`.sb`) loaded from `/app0/assets/misc/`.
  - Shader compilation via PSBC from GLSL through SPIR-V.
  - `displayctx` helpers for VideoOut and render-target registration.
  - Memory allocation via direct memory with WC garlic.
- Reuse: direct reuse of patterns; code is MIT-licensed. Stage D is already ported from this.
- Firmware evidence: examples do not state a specific firmware range; they are tested on jailbroken consoles with GoldHEN.

### 5.2 Stremio-PS4

- URL: `https://github.com/Navinas3460/Stremio-PS4`
- License: check repository (contains third-party code).
- Inspected source: `src/platform/platform_ps4.cpp`, `docs/ARCHITECTURE.md`.
- Findings:
  - Uses Piglet (EGL/GLES 2.0) and precompiled "swordfish" system shaders.
  - No runtime GLSL compilation; YUV-to-RGBA conversion is done on the CPU with SSE2.
  - DualShock 4 input via `scePad*`.
  - Networking via libcurl.
  - Verified on firmware 11.02.
  - Runs in `gde` category (system app) to get Piglet privileges.
- Reuse: strong reference for Piglet lifecycle, EGL sequence, precompiled shader loading, input, and networking. Category (`gde`) and memory limits must be respected.
- Relevance to Kodi: Piglet path gives a working GLES2 renderer but limited memory and no runtime shaders. Good for UI, not for heavy 3D.

### 5.3 love-ps4 (LÖVE 11.5)

- URL: `https://github.com/tomasmorello/love-ps4`
- Inspected: README, install docs, project structure.
- Findings:
  - Runs on GoldHEN; uses Mesa (zink on RADV) for OpenGL 4.6 Core.
  - GLSL is compiled at runtime with a shader cache on disk.
  - Audio via openal-soft over `sceAudioOut` (48 kHz).
  - DualShock 4 via SDL.
  - Filesystem under `/data/love/`.
  - Does not specify a narrow firmware range; requires GoldHEN.
- Reuse: demonstrates that a full Mesa/Vulkan stack with runtime GLSL is possible on PS4. Very heavy dependency and large port. Reuse as architecture reference, not direct code.
- Relevance to Kodi: could provide a complete GL renderer with runtime shaders, but maintenance and build complexity are high.

### 5.4 PS4GL_GNM

- URL: `https://github.com/markabrazuk336-maker/PS4GL_GNM`
- License: check repository.
- Inspected: README, source layout (`src/ps4gl.cpp`, `src/ps4gl_heap.c`).
- Findings:
  - OpenGL ES-style driver on top of GNM (PM4 command packets).
  - Its own GLSL-to-GCN shader compiler runs on the PC (stock LLVM).
  - Works in `gd` category (about 4.5 GiB memory).
  - Cube sample ran on PS4 Pro at 60 FPS; not tested on base PS4.
- Reuse: candidate for a `gd`-category GL-like renderer without Piglet. Young project, limited features, base PS4 untested.
- Relevance to Kodi: could bridge GNM and a higher-level GL API, but maturity is unproven.

### 5.5 SRB2-PS4

- URL: `https://github.com/iHaiDeeZ/SRB2-PS4`
- Inspected: README.
- Findings:
  - Software renderer scaled into VideoOut buffers.
  - SDL2 audio (`sceAudioOut`, 48 kHz) and SDL2 input (DualShock 4).
  - Explicitly notes that SDL's PS4 video driver needs Piglet's runtime shader compiler, which retail consoles lack.
  - Supports firmware 4.74–11.00 (per changelog references).
- Reuse: reference for SDL2 audio/input and software rendering fallback. Good fallback if GPU rendering fails.

### 5.6 PS4 Player (Lapy)

- URL: `https://github.com/Lapy055/PS4Player` (via GameBrew).
- Findings:
  - Unity-based media player; supports 5.00–11.00; plays MP4/MOV.
  - Not open-source implementation detail beyond the published source.
- Reuse: limited; useful as a compatibility reference.

### 5.7 PS4-OpenOrbis-Mono

- URL: `https://github.com/marcussacana/PS4-OpenOrbis-Mono`
- Findings:
  - Mono/.NET entry point for PS4 homebrew; tested on FW 6.72 and 9.00.
  - Uses OrbisGL.
- Reuse: reference for higher-level language runtimes; not directly relevant to native C++ Kodi.

### 5.8 AJ-GeforceNow-PS4

- URL: `https://github.com/AJfiles/AJ-GeforceNow-PS4`
- Findings:
  - Native C++ app streaming H.264 via WebRTC/libpeer; decodes with FFmpeg and presents via `libSceVideoOut`.
  - Demonstrates video decode + VideoOut presentation on PS4.
- Reuse: strong reference for video playback pipeline (FFmpeg decode → VideoOut), which is directly relevant to Kodi video playback.

## 6. Comparison: our implementation vs. proven implementations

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
| Graphics API level | Raw GNM (Stage D) or Piglet GLES2 (Stage C) | GNM, Piglet, Mesa, PS4GL_GNM, software | Multiple viable paths. |

## 7. Candidate architectures for native Kodi on PS4

### Option A — Native GNM renderer

- Build a renderer on OpenGNM with precompiled PS4 shaders.
- Feasible: Stage D proves submission works at the API level; sync is the open issue.
- Firmware 6.72: unverified for the full submit/EOP sequence.
- Dependencies: OpenOrbis toolchain, opengnm-psbc for shaders.
- Shader compilation: PC-side via PSBC; no runtime compilation.
- Multimedia: rendering only; video decode is separate (FFmpeg + VideoOut).
- Maintenance: high (manual GNM command buffers).
- Suitability for Kodi: good performance potential, but large engineering effort.

### Option B — Piglet / GLES renderer

- Use Piglet + EGL + precompiled swordfish shaders.
- Feasible: Stage C proved a GLES2 triangle on real hardware.
- Firmware 6.72: Piglet availability and operations unverified on 6.72.
- Dependencies: system Piglet/PrecompiledShaders modules (console-side).
- Shader compilation: none at runtime; limited to swordfish shaders.
- Multimedia: EGL rendering; video decode separate.
- Maintenance: medium.
- Suitability for Kodi: good for UI; limited shader flexibility; runs in `gde` category (less memory).

### Option C — SDL-based architecture

- Use SDL2 on PS4 (video via Piglet or software, audio via sceAudioOut, input via scePad).
- Feasible: SRB2-PS4 proves SDL2 audio/input work; SDL video needs Piglet (unavailable runtime compiler) or software fallback.
- Firmware 6.72: SRB2 supports 5.00–11.00.
- Dependencies: SDL2 PS4 port.
- Shader compilation: none (software or Piglet-limited).
- Multimedia: SDL audio/video APIs; video decode separate.
- Maintenance: medium.
- Suitability for Kodi: SDL gives a portable abstraction, but video rendering is limited without a GPU path.

### Option D — Hybrid architecture (recommended)

- Native PS4 platform layer: VideoOut, input, audio, storage, networking.
- Reusable rendering abstraction: start with a software/CPU renderer (proven in Stage B) for diagnostics, then add a GNM renderer (Stage D) or Piglet renderer (Stage C) once sync is solved.
- This matches the proven pattern in SRB2-PS4 (software renderer + SDL audio/input) and Stremio-PS4 (Piglet + precompiled shaders).
- Firmware 6.72: platform layer is proven; GPU path is the open risk.
- Dependencies: OpenOrbis toolchain, FFmpeg (for video, later).
- Shader compilation: PC-side via PSBC for GNM; swordfish for Piglet.
- Multimedia: platform layer can host FFmpeg decode + VideoOut presentation (per AJ-GeforceNow-PS4).
- Maintenance: medium-high.
- Suitability for Kodi: best balance of proven platform code and incremental GPU work.

Recommendation: adopt Option D. Keep the CPU diagnostic screen and software fallback (proven) while solving GPU sync. Reuse Stremio-PS4 patterns for Piglet/EGL if a `gde` build is acceptable, or continue the GNM path for `gd` category with more memory.

## 8. Phased Kodi implementation roadmap

### Milestone 1 — Stable native application lifecycle

- Prerequisites: OpenOrbis toolchain, `gd` packaging.
- References: Stage B, SRB2-PS4.
- Files: `app/src/stage_b.c`, `app/Makefile`.
- Acceptance: app starts, logs, exits cleanly to home screen.
- Prove on console: launch and exit without crash.

### Milestone 2 — Reliable graphics initialization and synchronization

- Prerequisites: Stage D sync fix.
- References: freegnm-examples/triangle, Stage D.
- Files: `app/src/stage_gnm.c`, `app/src/misc.c`, `app/src/memalloc.c`.
- Acceptance: triangle renders and stays visible; sync no longer times out.
- Prove on console: checkpoint 10 passes; frames present.

### Milestone 3 — Reusable 2D renderer

- Prerequisites: Milestone 2.
- References: Stremio-PS4 (renderer), freegnm.
- Files: new renderer module.
- Acceptance: draw rectangles, images, and text via GNM or Piglet.
- Prove on console: 2D scene renders at stable frame rate.

### Milestone 4 — Text rendering and Unicode support

- Prerequisites: Milestone 3.
- References: Stremio-PS4 (FreeType glyph atlas), font8x8.
- Files: font module, text atlas.
- Acceptance: render Latin and Persian text with RTL layout.
- Prove on console: Persian/RTL text visible and correct.

### Milestone 5 — Texture and image rendering

- Prerequisites: Milestone 3.
- References: Stremio-PS4 (image loading), SRB2.
- Files: texture loader.
- Acceptance: load and display PNG/JPEG textures.
- Prove on console: image displays correctly.

### Milestone 6 — Controller navigation and UI interaction

- Prerequisites: Milestone 3.
- References: Stage C (scePad), Stremio-PS4.
- Files: input module.
- Acceptance: navigate a menu with DualShock 4.
- Prove on console: all buttons mapped and responsive.

### Milestone 7 — Audio output

- Prerequisites: platform layer.
- References: SRB2-PS4 (SDL2 audio), love-ps4 (openal-soft).
- Files: audio module using `sceAudioOut`.
- Acceptance: play a WAV/OGG file.
- Prove on console: audio audible, no crackling.

### Milestone 8 — Video decoding and playback

- Prerequisites: Milestone 7, VideoOut.
- References: AJ-GeforceNow-PS4 (FFmpeg + VideoOut).
- Files: video decoder module.
- Acceptance: decode and present an MP4 file.
- Prove on console: video plays smoothly.

### Milestone 9 — Subtitle rendering (Persian text and RTL)

- Prerequisites: Milestones 4 and 8.
- References: Stremio-PS4 (subtitle parsing).
- Files: subtitle module.
- Acceptance: render Persian subtitles over video with RTL.
- Prove on console: subtitles visible and correctly laid out.

### Milestone 10 — USB storage browsing

- Prerequisites: platform layer.
- References: PS4 Player, SRB2-PS4.
- Files: filesystem module.
- Acceptance: list and open files from USB.
- Prove on console: files listed and playable.

### Milestone 11 — Network file access

- Prerequisites: platform layer.
- References: Stremio-PS4 (libcurl, range reader).
- Files: network module.
- Acceptance: browse and read remote files.
- Prove on console: remote file accessible.

### Milestone 12 — HTTP playback and remote media sources

- Prerequisites: Milestones 8 and 11.
- References: Stremio-PS4, AJ-GeforceNow-PS4.
- Files: HTTP streaming module.
- Acceptance: play HTTP media stream.
- Prove on console: stream plays without stall.

### Milestone 13 — Kodi application integration

- Prerequisites: Milestones 1–12.
- References: Kodi upstream (not PS4-specific).
- Files: Kodi port layer.
- Acceptance: Kodi UI launches and browses media.
- Prove on console: Kodi runs on PS4.

### Milestone 14 — Performance optimization and stability testing

- Prerequisites: Milestone 13.
- References: all.
- Files: profiling, optimization.
- Acceptance: stable playback for extended sessions.
- Prove on console: no crash over 30 minutes.

## 9. Main unresolved technical risks

1. Stage D GPU synchronization failure (label stays 9). Root cause unproven; firmware 6.72 compatibility of the GNM submit/EOP sequence is unverified.
2. Piglet availability and memory limits on firmware 6.72 for a `gde` build.
3. No audio implementation yet; `sceAudioOut` path needs validation.
4. No video decode implementation yet; FFmpeg on PS4 needs validation.
5. Runtime shader compilation is unavailable on retail consoles; all shaders must be precompiled (PSBC or swordfish).
6. Persian text and RTL layout require a font and shaping library (e.g., FreeType + HarfBuzz) not yet integrated.
7. Network and storage access need validation on firmware 6.72.

## 10. Source references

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
- `/tmp/freegnm-examples/triangle/src/main.c`
- `/tmp/freegnm-examples/shared/src/misc.c`
- `/tmp/Stremio-PS4/src/platform/platform_ps4.cpp`
- `/tmp/Stremio-PS4/docs/ARCHITECTURE.md`
- `/tmp/PS4GL_GNM/README.md`, `src/ps4gl.cpp`

## 11. Commit history (Stage D)

- `3457e16` — Stage D: isolated native GNM triangle proof-of-concept.
- `a347f40` — Stage D: verify checkpoints, bounded sync, CPU diagnostics.
- `f7bae62` — Stage D: add missing clear.frag.sb and meaningful checkpoint errors.

No application code was modified for this research document.
