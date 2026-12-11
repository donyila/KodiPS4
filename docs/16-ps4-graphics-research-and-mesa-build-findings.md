# PS4 Graphics Research and Mesa Build Findings

Repository: `donyila/KodiPS4`
Branch: `freebuff/75ba26ef615539573c3c7a6d`
Document: `docs/16-ps4-graphics-research-and-mesa-build-findings.md`

This document consolidates all research, measurements, decisions, and open
questions gathered during the PS4 graphics investigation. It is a
documentation-only artifact. No application code, Makefile, stage, asset, PKG,
or firmware file was changed to produce it.

Deep detail for individual topics lives in
`docs/14-ps4-homebrew-research-and-kodi-roadmap.md` and
`docs/15-mesa-ps4-feasibility-and-test-plan.md`; this document points to those
files rather than duplicating them.

## 1. Scope and evidence labels

- Work only on branch `freebuff/75ba26ef615539573c3c7a6d`.
- Main, Stage B, Stage C, and Stage D remain untouched.
- No real hardware test was performed in this consolidation task.
- No application source code, Makefile, or PKG was changed.

Evidence labels:

- **Confirmed on console**: observed on real PS4 hardware by the user.
- **Build-time validated**: verified by build, `readoelf`, `check_pkg.py`, or
  package extraction, but not on console.
- **Source-code evidence**: verified from source code or build configuration,
  but not executed.
- **Hypothesis**: not yet verified.
- **Known limitation**: a documented constraint not yet solved.
- **Unverified on 6.72**: no direct evidence on firmware 6.72.
- **Estimate**: derived by reasoning, not measurement.

## 2. Project objective and graphics architecture

### 2.1 Objective

The eventual goal is a reliable graphics path for Kodi on PS4, preferably
supporting Kodi's existing OpenGL rendering requirements.

### 2.2 Investigated architecture

```
Application (OpenGL / GLES)
  -> Mesa EGL (platform_orbis.c)
  -> Zink (Gallium driver: OpenGL to Vulkan)
  -> RADV (Vulkan driver for AMD Liverpool/Gladius)
  -> Orbis winsys (ac_orbis_drm.c: no DRM, direct memory)
  -> sceVideoOut (wsi_orbis.c: flip)
  -> PS4 display
```

Roles:

- **Mesa EGL** (`src/egl/drivers/dri2/platform_orbis.c`): creates the EGL
  display, chooses configs, creates window surfaces and contexts. Registers
  driver name `"zink"`.
- **Zink**: translates OpenGL calls into Vulkan.
- **RADV**: the only Vulkan driver that runs on the PS4's AMD
  Liverpool/Gladius GPU. Without RADV, Zink has no Vulkan device.
- **Orbis winsys** (`src/amd/common/ac_orbis_drm.c`): replaces the Linux DRM
  winsys. Allocates direct memory (ONION arena), submits command buffers via
  `sceGnmSubmitCommandBuffers`, manages fences.
- **wsi_orbis** (`src/vulkan/wsi/wsi_orbis.c`): presentation. Opens its own
  VideoOut handle, registers scan-out buffers, submits flips.

### 2.3 Why this route

Zink/RADV is the only path that gives Kodi a working OpenGL context with
runtime GLSL compilation. Piglet is GLES 2.0 only with precompiled PSSL. GNM
direct needs PSBC shader compilation for every define combination. llvmpipe is
too slow for 1080p and has no PS4 port.

### 2.4 Distinction from other routes

- **Piglet/EGL/GLES**: system-provided GLES 2.0, only 3 precompiled swordfish
  shaders, no runtime GLSL, runs in `gde` (about 768 MiB). Proven on FW 11.02.
- **Native GNM**: raw PM4 command buffers, precompiled `.sb` shaders via PSBC,
  full control, runs in `gd` (about 4.5 GiB). Sync unverified on 6.72.
- **CPU framebuffer**: software rendering into VideoOut buffers. Proven (Stage B).
  Too slow for Kodi UI but useful as diagnostic fallback.

## 3. Existing stages and verified status

Stage identifiers (preserved, unchanged):

- Main: `KODI00001` (CONTENT_ID `IV0000-KODI00001_00-KODIPS4NATIVE000`)
- Stage B: `KODI00002`
- Stage C: `KODI00003`
- Stage D: `KODI00004` (CONTENT_ID `IV0000-KODI00004_00-KODIGNMTEST00001`)

### 3.1 Main

- Native CPU framebuffer and VideoOut.
- Two 1920x1080 A8B8G8R8 buffers.
- Menus, color bars, DS4 input, analog controls, About and exit.
- Confirmed on the user's console (firmware 6.72).

### 3.2 Stage B

- Native CPU VideoOut diagnostic.
- Confirmed on the user's console: startup, VideoOut, direct memory, buffer
  registration, CPU framebuffer drawing, presentation for about 20 seconds.

### 3.3 Stage C (corrected)

Confirmed on the user's console (EGL init only):

- Piglet module loading (`libScePigletv2VSH.sprx`,
  `libScePrecompiledShaders.sprx`).
- `eglGetDisplay`, `eglInitialize`, `eglBindAPI(EGL_OPENGL_ES_API)`,
  `eglChooseConfig`, `eglCreateWindowSurface`, `eglCreateContext`,
  `eglMakeCurrent`.

NOT confirmed:

- A real GLES triangle render. The earlier claim of a real GLES triangle was
  erroneous. No GPU draw was verified on the user's console.

Known facts:

- Piglet provides OpenGL ES 2.0 on PS4.
- Piglet runs only in system-category apps (`gde`, about 768 MiB).
- Retail consoles lack a runtime GLSL compiler. Shaders must be precompiled.
- `eglSwapInterval(g_display, 0)` is used because `eglSwapBuffers` blocks
  forever on Piglet with vsync enabled.
- Controller input uses `scePadInit` and `scePadOpen`.

### 3.4 Stage D (GNM experiment)

Precompiled shader binaries generated via the documented PSBC pipeline:

- `tri.vert.sb` (296 bytes), `tri.frag.sb` (248 bytes), `clear.frag.sb`
  (248 bytes). All have valid PSSL/GNM headers.
- Validation: `python3 tests/verify_sb.py` -> `ALL TESTS PASSED` (8 shader
  stages).

Memory:

- Garlic allocator, 64 MiB, `ORBIS_KERNEL_WC_GARLIC`.
- Render target: `GNM_FMT_R8G8B8A8_SRGB`, 1920x1080.
- Sync label: `uint64_t*` in garlic memory, initialized to 9.
- EOP: `gnmDrawCmdEventWriteEop(&cmdbuf, GNM_CACHE_FLUSH_TS, label,
  GNM_DATA_SEL_SEND_DATA64, 1)`.

Checkpoints (11 total, each reported to CPU screen and `/dev/klog` with prefix
`stage-gnm:`):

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

Console result:

- Checkpoint 9 passed (`sceGnmSubmitCommandBuffers` returned 0).
- Checkpoint 10 failed: `[FAIL] 10. GPU completion/synchronization 0x00000009`.
- `0x00000009` is the initial label value, not an API error. The GPU never
  wrote 1 to the label. The command stream either did not reach the EOP, or
  the CPU never observed the write.

Known failures and corrections:

- Failure A (resolved): `clear.frag.sb` was missing from the package. Fixed in
  commit `f7bae62`. Package SHA-256:
  `1615e167707b32b5685c496bd510df7d89c09dff3b85043616d13941ce082986`.
- Failure B (open): checkpoint 10 sync failure. No code change made yet.

Hypotheses (unverified): WC memory coherency, GPU hang before EOP, firmware
6.72 sequence differences, render target or command buffer visibility.

## 4. Open-source project research

### 4.1 OpenGNM ecosystem

- `PS4-OpenGNM/opengnm`: clean-rewrite PS4 GNM library, `sceGnm*`/`sceGpa*`
  drop-in API. MIT.
- `PS4-OpenGNM/freegnm-examples`: triangle example that Stage D was ported
  from. Uses `displayctx`, `memalloc`, WC garlic.
- `PS4-OpenGNM/opengnm-psbc`: PSBC shader compiler. Commit pinned:
  `28697f007862427ebec54388ec972ce6e3545912`. MIT.
- `PS4-OpenGNM/opengnm-stack`: umbrella repository.

### 4.2 Stremio-PS4

- URL: `https://github.com/Navinas3460/Stremio-PS4`
- Commit inspected: `6187b8d9eaf8513b2d820111e35620cabf8ddabd`
- License: GPL-3.0. Firmware evidence: "Verified on FW 11.02." Unverified on 6.72.

Key findings:

- Piglet/GLES2 usage with only 3 precompiled swordfish shaders.
- YUV-to-RGBA conversion on CPU with SSE2 (about 4 ms per 1080p frame).
- Texture rows must be padded to a multiple of 32 pixels.
- `eglSwapBuffers` blocks with vsync; vsync disabled, fps capped manually.
- DualShock 4 input via `scePad*`.
- HTTP via `libSceHttp` (not libcurl); `getaddrinfo` fails, uses
  `sceNetResolverStartNtoa`.
- Audio via `sceAudioOut`, 48 kHz, s16 stereo, grain 1024.
- FreeType + HarfBuzz + Noto fallback fonts, bidi for RTL/Persian.
- FFmpeg software decode and AvPlayer hardware decode (MP4/H.264 only).
- GNM driver loaded only for AvPlayer; `sceGnmSubmitDone` called only when
  system UI covers the app (suspend avoidance), not for rendering sync.
- Runs in `gde` (system app, about 768 MiB).

Useful as a platform reference (Piglet lifecycle, EGL, input, audio, video,
networking, text). Not a direct replacement for Kodi's full GLSL renderer
because only 3 shader programs exist.

### 4.3 LÖVE-PS4 (love-ps4)

- URL: `https://github.com/tomasmorello/love-ps4`
- Commit inspected: `49a36cc40e4cf9c3bdcd6b78f9b6535fab98a5f0`
- License: zlib for port code; third parties keep their licenses.
- Firmware evidence: requires GoldHEN; no narrow firmware range. Gen1Recomp runs
  end to end on real hardware. Unverified on 6.72 specifically.

Key findings:

- Uses Mesa (Zink on RADV) for OpenGL 4.6 Core.
- GLSL compiled at runtime with shader cache on disk (`/data/love/cache`).
- Audio via openal-soft over `sceAudioOut` (48 kHz).
- DualShock 4 via SDL.
- Filesystem under `/data/love/`.
- Most promising route for Kodi's OpenGL renderer, but 6.72 unproven.

### 4.4 Other projects

- `markabrazuk336-maker/PS4GL_GNM`: OpenGL ES-style driver on GNM. Young.
  Base PS4 untested. Unverified on 6.72.
- `iHaiDeeZ/SRB2-PS4`: software renderer + SDL2 audio/input. Supports
  4.74-11.00. Unverified on 6.72.
- `Lapy055/PS4Player`: Unity media player, 5.00-11.00. Unverified on 6.72.
- `marcussacana/PS4-OpenOrbis-Mono`: Mono/.NET entry point. Tested on 6.72
  and 9.00. Uses OrbisGL.
- `AJfiles/AJ-GeforceNow-PS4`: native C++ H.264 streaming via FFmpeg + VideoOut.

## 5. Stage D versus RADV synchronization

### 5.1 Stage D (native GNM)

- Memory: `ORBIS_KERNEL_WC_GARLIC` (write-combined).
- One EOP event (`GNM_CACHE_FLUSH_TS`, `GNM_DATA_SEL_SEND_DATA64`, value 1).
- No `sceGnmFlushGarlic` or `sfence` before submit.
- `sceGnmSubmitDone` called after presentation.
- Bounded 5-second wait on the WC label.

### 5.2 RADV (ac_orbis_drm.c)

- Memory: `ORBIS_KERNEL_WB_ONION` (cached, coherent) for the fence label.
- Two EOP events: first drains engines (`TCL1_ACTION_EN | TC_ACTION_EN`),
  second writes the ticket.
- `sceGnmFlushGarlic()` before every submit.
- `__builtin_ia32_sfence()` before every submit.
- `sceGnmSubmitDone` is NOT called (explicitly skipped).
- Bounded wait (`ORBIS_WAIT_CAP_NS` = 5 s) with `sceKernelUsleep(50)`.

### 5.3 Why the difference could matter

1. **Memory type**: RADV uses WB_ONION (coherent). Stage D uses WC_GARLIC
   (not CPU-coherent). On WC memory, CPU reads may return stale data. This is
   the most significant difference and a plausible cause of Stage D's failure.
2. **EOP count**: RADV's first EOP drains GPU caches before the write.
3. **Flush operations**: RADV drains write-combined buffers and CPU store buffers.

This is a hypothesis, not a proven fix. RADV uses the same
`sceGnmSubmitCommandBuffers` API, and 6.72 behavior is unverified for both.

### 5.4 OpenGL synchronization path

```
glFenceSync -> glFlush -> glClientWaitSync
  -> Zink fence_finish (threaded submit wait, threaded context wait)
  -> zink_screen_timeline_wait -> vkWaitSemaphores
  -> RADV orbis_sync_wait (polls orbis_fence_label)
```

- `glClientWaitSync` timeout is propagated but not strictly bounded end-to-end.
  Intermediate Zink waits consume time before the final RADV wait.
- `glFinish` blocks indefinitely (no timeout). Do not use it for diagnostics.
- `eglSwapBuffers` does not independently prove GPU completion.
- Standalone apps must not read RADV's private `orbis_fence_label`.

## 6. VideoOut ownership and lifecycle

Source findings (from `platform_orbis.c` and `wsi_orbis.c`):

- CPU VideoOut can stay open through EGL init and window-surface creation.
- `wsi_orbis` opens its own VideoOut handle at swapchain creation.
- Swapchain creation happens in the present path (`eglSwapBuffers`), not in
  `eglMakeCurrent` or surface creation.
- `eglMakeCurrent` does not trigger swapchain creation (kopper present path).
- Recommended design: release the CPU VideoOut handle immediately before the
  first `eglSwapBuffers`. The last CPU frame stays on screen until Mesa
  presents.

Unresolved questions:

- Whether simultaneous VideoOut handles are allowed on 6.72.
- Whether `sceVideoOutClose` is sufficiently synchronous.
- Whether recovery after EGL failure is reliable (plausible but unproven).

## 7. Mesa repositories and exact pinned revisions

| Repository | Revision | Role |
|---|---|---|
| `orbis-ports/mesa-ps4` | `1a59cc147b54e3970814b37313e2f27357672e9d` (26.3.0-devel, branch `orbis`) | Mesa fork for PS4 |
| `orbis-compat` | `6922a7b6f4291a28edd239f1a4db50ed7aa00359` | libc/pthread shims, compat archive |
| `orbis-porting-kit` | `213b0c38ff25ea7ca402c8844a6494086d0f1cae` | build scripts, cross file, linker script, env |
| OpenOrbis PS4 Toolchain | v0.5.4 (commit `b458dfd9d2f5c40aa249b127c9b9b4488afdc686`) | clang 18, ld.lld 18, link.x, crt1.o, packaging tools |
| `tomasmorello/love-ps4` | `49a36cc40e4cf9c3bdcd6b78f9b6535fab98a5f0` | architecture reference |
| `orbis-ports/SDL2` | `8967814a1e2c1a7ffd9da5c3eb8ffbeec4aed81a` | SDL2 PS4 backend reference |

Cloned and inspected in this work: mesa-ps4, orbis-compat, orbis-porting-kit.
Documented references only: love-ps4, SDL2, OpenGNM, Stremio-PS4.

## 8. Exact Mesa build pipeline

Entry point: `env/mesa-ps4/ps4/build.sh` (doorway) -> `build-support/orbis/build.sh`.

Sequence:

1. Resolve overlay (orbis-compat by `include/orbis_prefix.h`) and kit (by
   `scripts/ps4/orbis-env.sh`). Source `orbis-env.sh`.
2. Pre-checks: `src/amd/vulkan` exists, `link.x` exists, `nix` on PATH
   (hard gate), `ac_orbis_drm.c` present (soft note), orbis-compat include
   present, `orbis-compat/build/liborbis-compat.a` present (hard gate),
   `orbis.ini.in` present, `-lorbis-compat` in generated cross file.
3. Create empty cross prefix `${WORK}/cross/lib/pkgconfig`.
4. Generate Meson cross file by `sed` over `orbis.ini.in`.
5. Compute build identity (git HEAD + working-tree hash) for
   `RADV_BUILD_ID_OVERRIDE`.
6. Fetch zlib wrap once (`meson subprojects download zlib`) if missing.
7. Configure: `meson setup build-orbis --cross-file ...` with options (see 8.1).
   Stamp check wipes `build-orbis` if cross file hash changed.
   Post-check: `grep 'Checking for function "sysconf" : YES'`.
8. Build: `ninja -C build-orbis -k 0`.
9. Vulkan link probe: `tools/linkprobe.sh`.
10. GL link probe: `tools/gllinkprobe.sh` (dies if `libEGL.a` missing).
11. Optional: `--host-too`, `--host-orbis`, `--regress`, `--mingw`.

### 8.1 Important Meson configuration

- `-Dvulkan-drivers=amd`
- `-Dgallium-drivers=zink`
- `-Dopengl=true -Dgles1=enabled -Dgles2=enabled`
- `-Degl=enabled -Dglx=disabled -Dgbm=disabled -Dglvnd=disabled`
- `-Dvideo-codecs=` (empty)
- `-Dllvm=disabled`
- `-Dxmlconfig=disabled`
- `-Dbuildtype=release`
- `-Dplatforms=orbis`
- `-Dzlib=enabled -Dshader-cache=enabled -Dforce_fallback_for=zlib`
- `-Dradv-build-id=${ORBIS_BUILD_ID}`
- `-Dzstd=disabled -Dvalgrind=disabled -Dlmsensors=disabled -Dlibunwind=disabled`
- `-Ddefault_library=static -Dwrap_mode=nodownload`

The core build intentionally produces both RADV and Zink/EGL/GLES in one Meson
tree. The script comment explains why: "ONE BUILD, BOTH APIs" -- splitting them
produced two trees never compiled against each other.

### 8.2 Why orbis-compat must be pre-built

`build-support/orbis/build.sh:103` dies unless
`orbis-compat/build/liborbis-compat.a` exists. Meson's
`cc.has_function('sysconf')` is a link test that needs `liborbis-compat.a`.
Without it, `HAVE_SYSCONF` goes unset and `util/os_misc.c` fails with
`#error Unsupported *BSD`.

## 9. Build dependencies and version corrections

### 9.1 Hard requirements

- Nix (`command -v nix`, hard gate in `build.sh:51`).
- Meson >= 1.4.0 (`meson.build:9`). Host Meson 1.12.1 satisfies this minimum.
  However, the scripts invoke Meson through `nix develop nixpkgs#mesa`, so host
  Meson is not necessarily used. The Nix-provided Meson version was not
  verified (no nix config in the pinned tree).
- Ninja (used by the build; version not pinned in source).
- Python >= 3.10 (`meson.build:1218`).
- clang / clang++ / ar / strip (defaults; overridable via `ORBIS_CC` etc.).
- ld.lld (linker).
- glslang >= 12.2 (`meson.build:807`, because `with_bvh` derives from
  `with_amd_vk`). Available glslang 11.16.7.0 is too old.
- OpenOrbis toolchain v0.5.4 (checked only by `link.x` existence).
- orbis-compat (must be pre-built).
- orbis-porting-kit (templates and scripts).

### 9.2 Optional / disabled

- LLVM: disabled (`-Dllvm=disabled`). Not required for this target.
- libdrm: null_dep on `platforms=orbis` (`meson.build:865-867`).
- expat: not required (`-Dxmlconfig=disabled`).
- valgrind, libunwind, lmsensors, zstd: disabled.
- SPIR-V tools: not required (with_clc false for zink-only config).
- zlib: enabled, obtained via Mesa wrap (`subprojects/zlib-1.3.1`).
- CMake: not required by the core PS4 Mesa build. The cross file sets
  `cmake = 'false'` deliberately (`orbis.ini.in:53-57`). CMake is relevant only
  to optional consumers (Tempest, CTS, OpenGothic) and auxiliary workflows.

### 9.3 Compatibility notes

- LLVM 18.1.8 runs only with `LD_LIBRARY_PATH=/tmp/oo/compatlib` (libtinfo.so.5).
  Build scripts do not set this.
- No version pin is enforced for OpenOrbis; only `link.x` existence is checked.
- A trivial ELF compile/link does not prove Mesa can compile or link.

## 10. Toolchain and ABI findings

- Target triple: `x86_64-pc-freebsd12-elf` (`orbis.ini.in`).
- System: `freebsd`, CPU family `x86_64`, little-endian.
- Compiler flags: `--target=x86_64-pc-freebsd12-elf`, `--sysroot`, `-fPIC`,
  `-funwind-tables`, `-D__PS4__ -DPS4 -D__ORBIS__ -D_BSD_SOURCE=1`, with
  orbis-compat include first, then SDK include.
- Linker: `ld.lld`, `-pie`, `--script=orbis-tls.ld`, `--eh-frame-hdr`,
  `--no-rosegment`, libs `-lorbis-compat -lc -lkernel -lc++`, crt1.o last.
- orbis-compat provides: libc type corrections (4 pthread types), futex shim,
  sysconf rename, libc16 objects (16-bit mbtowc for regcomp/regexec/vfscanf),
  crt objects (crt1.o etc.).
- orbis-porting-kit provides: `orbis.ini.in`, `orbis-tls.ld` (corrected for
  `.tdata.*`), `ps4-openorbis.cmake`, `orbis-env.sh`.

## 11. Environment preparation and audit history

### 11.1 Measured current environment

- `nproc`: 4
- `free -h`: total 8.0 GiB, free 7.9 GiB, swap 0
- `df -h /`: 11 G size, 331 M available (97% used)
- `df -h /workspace`: 21 G size, 14 G available (33% used)
- `du -sh env/mesa-ps4`: 473 M
- `du -sh env/llvm-18`: 4.6 G
- `du -sh env/oo_ps4_toolchain`: 285 M

### 11.2 CPU/RAM discrepancy (unresolved)

Earlier preparation report: 2 CPU cores, 4 GiB RAM.
Later audit: 4 CPU cores, 8 GiB RAM.

The earlier environment cannot be inspected now. The discrepancy is unresolved:
either the environment changed between sessions, or the earlier measurement was
incorrect. No explanation is invented.

### 11.3 Installed user-space tools

- OpenOrbis v0.5.4 (extracted, `link.x` present).
- LLVM/Clang 18.1.8 (extracted, runs with `LD_LIBRARY_PATH=/tmp/oo/compatlib`).
- Meson 1.12.1 (satisfies >= 1.4.0; host Meson is not used by the build
  scripts, which invoke Meson via `nix develop nixpkgs#mesa`).
- Ninja 1.13.2 (in `/tmp/mesonenv`).
- glslang 11.16.7.0 (in `/tmp/glslang`, too old, need >= 12.2).
- CMake: absent.
- Nix: absent (installation blocked by no root / non-writable `/`).

### 11.4 Nix installation failure

`env/try-nix.sh` attempted to bind-mount `env/nixstore` to `/nix` and run the
Nix installer. It failed because the root filesystem is not writable even under
a user namespace. Nix requires a persistent, writable `/nix`.

## 12. Disk and resource estimates

All values below are estimates, not measurements.

- Nix closure for `nixpkgs#mesa`: approximately 5-10 GiB, unmeasured.
- Mesa build directory (`build-orbis`): approximately 1-3 GiB, unmeasured.
- Source tree: 473 MiB (measured).
- LLVM extracted: 4.6 GiB (measured).
- OpenOrbis toolchain: 285 MiB (measured).
- Safer recommended free space: 25-30 GiB on one writable filesystem (estimate).
  The Nix store, build directory, source tree, temporary downloads, extracted
  archives, and final artifacts may coexist on the same filesystem.
- Build time on 2 cores: 30-90 minutes, estimated and unverified.

The previous "at least 20 GiB" recommendation was a cautious estimate, not a
measured minimum. It did not separately count temporary downloads and extracted
archives.

## 13. Firmware 6.72 compatibility matrix

| Feature / assumption | Source evidence | Classification | 6.72 test status | Evidence still required |
|---|---|---|---|---|
| GNM submission (`sceGnmSubmitCommandBuffers`) | `ac_orbis_drm.c` | Source-confirmed | Not tested on 6.72 | Console run of RADV submit |
| EOP synchronization (two-EOP sequence) | `ac_orbis_drm.c:332-361` | Firmware-dependent, unverified | Not tested on 6.72 | Console run of RADV fence |
| WB_ONION coherency | `ac_orbis_drm.c:3095` comment, arena alloc | Firmware-dependent, unverified | Not tested on 6.72 | Console run |
| WC_GARLIC memory | `wsi_orbis.c`, Stage D | Firmware-dependent, unverified | Not tested on 6.72 | Console run |
| `sceGnmFlushGarlic` | `ac_orbis_drm.c:4158,9743` | Firmware-dependent, unverified | Not tested on 6.72 | Console run |
| Direct memory alloc/map | `ac_orbis_drm.c` arena ladder | Firmware-dependent, unverified | Not tested on 6.72 | Console run |
| VideoOut lifecycle | `wsi_orbis.c`, `platform_orbis.c` | Source-confirmed (design) | Not tested on 6.72 | Console run of wsi_orbis flip |
| Kernel APIs / firmware symbols | OpenOrbis headers | Unknown | Not tested on 6.72 | Console run |
| EGL initialization | `platform_orbis.c` | Source-confirmed (design) | Not tested on 6.72 | Console run of Stage E checkpoints 6-12 |
| Mesa/Zink/RADV rendering | `platform_orbis.c`, `wsi_orbis.c` | Source-code evidence | Not tested on 6.72 | Console run of full diagnostic |
| OpenOrbis v0.5.4 on 6.72 | Main, Stage B, Stage C | Actual PS4 tested | Confirmed (EGL init) | -- |
| Stage B CPU VideoOut | `app/src/stage_b.c` | Actual PS4 tested | Confirmed | -- |
| Stage D GNM sync | `app/src/stage_gnm.c` | Actual PS4 tested | Fails (label stays 9) | Root cause unknown |
| `ac_drm_query_firmware_version` | returns 0 on gfx7 | Source-confirmed | Inert on this generation | -- |

Classifications used: Source-confirmed, Agent-side build/link verified, Actual PS4
tested, Firmware-dependent / unverified, Unknown, Not tested.

## 14. Decisions and future roadmap

Current decisions:

1. Main, Stage B, Stage C, and Stage D must remain intact.
2. Stage C is a confirmed EGL initialization path, not a confirmed general GPU
   renderer.
3. Stage D is a diagnostic GNM experiment whose GPU completion remains
   unresolved.
4. Mesa/Zink/RADV is the leading candidate for Kodi's general OpenGL
   rendering needs.
5. Mesa has not yet been built in this project.
6. No independent Mesa diagnostic application exists yet.
7. Firmware 6.72 compatibility remains unknown.
8. Stage E must not be created until feasibility and hardware-test
   prerequisites are met.

Cautious future sequence:

1. Choose an isolated build environment with root access and adequate storage
   (recommended: fresh Debian/Ubuntu VM/container, Option C).
2. Install and verify Nix.
3. Build orbis-compat.
4. Configure and build Mesa at the pinned revisions.
5. Pass both Vulkan and GL link probes.
6. Develop an independent minimal GL diagnostic only after the Mesa build
   succeeds.
7. Test on the actual PS4 running firmware 6.72.
8. Review evidence and obtain explicit authorization before creating Stage E.

## 15. References

Repository URLs and pinned revisions:

- KodiPS4: `https://github.com/donyila/KodiPS4`, branch
  `freebuff/75ba26ef615539573c3c7a6d`.
- mesa-ps4: `https://github.com/orbis-ports/mesa-ps4`, commit
  `1a59cc147b54e3970814b37313e2f27357672e9d`.
- orbis-compat: `https://github.com/orbis-ports/orbis-compat`, commit
  `6922a7b6f4291a28edd239f1a4db50ed7aa00359`.
- orbis-porting-kit: `https://github.com/orbis-ports/orbis-porting-kit`, commit
  `213b0c38ff25ea7ca402c8844a6494086d0f1cae`.
- love-ps4: `https://github.com/tomasmorello/love-ps4`, commit
  `49a36cc40e4cf9c3bdcd6b78f9b6535fab98a5f0`.
- OpenOrbis PS4 Toolchain: v0.5.4, commit
  `b458dfd9d2f5c40aa249b127c9b9b4488afdc686`.
- SDL2 (orbis-ports): `https://github.com/orbis-ports/SDL2`, commit
  `8967814a1e2c1a7ffd9da5c3eb8ffbeec4aed81a`.
- Stremio-PS4: `https://github.com/Navinas3460/Stremio-PS4`, commit
  `6187b8d9eaf8513b2d820111e35620cabf8ddabd`.
- OpenGNM: `https://github.com/PS4-OpenGNM/opengnm`.
- freegnm-examples: `https://github.com/PS4-OpenGNM/freegnm-examples`, commit
  `ffd055563e5b849ebef1b276ba29e730199670f8`.
- opengnm-psbc: `https://github.com/PS4-OpenGNM/opengnm-psbc`, commit
  `28697f007862427ebec54388ec972ce6e3545912`.

Related documents in this repository:

- `docs/14-ps4-homebrew-research-and-kodi-roadmap.md`
- `docs/15-mesa-ps4-feasibility-and-test-plan.md`
- `docs/13-stage-d-psbc-build.md`
- `docs/10-shader-feasibility.md`
