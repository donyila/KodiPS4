# Mesa/Zink/RADV Feasibility Study and Minimal Test Plan

Repository: `donyila/KodiPS4`
Branch: `freebuff/75ba26ef615539573c3c7a6d`
Document: `docs/15-mesa-ps4-feasibility-and-test-plan.md`

This document is a feasibility study. No application code, Makefile, stage
configuration, PKG, or binary was changed to produce it. The study examines
whether Mesa-based OpenGL rendering through Zink/RADV can be brought up on the
user's PS4 Slim (firmware 6.72, GoldHEN 2.4b16.5), and proposes an isolated
diagnostic stage for later work.

## 1. Scope and constraints

- Work only on branch `freebuff/75ba26ef615539573c3c7a6d`.
- Do not modify `main`.
- Do not merge branches or create pull requests.
- Preserve Main, Stage B, Stage C, and Stage D.
- Do not modify existing stages or their build configurations.
- Do not begin integrating Mesa into Kodi.
- Do not change firmware, system files, or the user's local environment.
- Do not bundle proprietary Sony files, firmware files, or confidential SDK
  components.
- Do not claim compatibility with firmware 6.72 without actual evidence.
- Do not claim hardware testing unless the user performs it on the physical
  console.
- Do not commit large generated binaries, toolchains, or build artifacts.

## 2. Evidence labels used in this document

- **Confirmed on console**: observed on real PS4 hardware by the user.
- **Build-time validated**: verified by build, `readoelf`, `check_pkg.py`, or
  package extraction, but not on console.
- **Source-code evidence**: verified from source code or build configuration,
  but not executed.
- **Hypothesis**: not yet verified; stated as a candidate explanation.
- **Known limitation**: a documented constraint not yet solved.
- **Unverified on 6.72**: no direct evidence on firmware 6.72.

## 3. Verified architecture

### 3.1 Rendering chain

Source-level inspection of `orbis-ports/mesa-ps4` (branch `orbis`) and
`orbis-ports/orbis-porting-kit` confirms the following chain:

```
Application (OpenGL 4.6 / GLES)
  -> Mesa EGL (platform_orbis.c)
  -> Zink (Gallium driver: OpenGL to Vulkan)
  -> RADV (Vulkan driver for AMD Liverpool/Gladius)
  -> orbis winsys (ac_orbis_drm.c: no DRM, direct memory)
  -> sceVideoOut (wsi_orbis.c: flip)
  -> PS4 display
```

Key facts from source:

- Mesa's EGL platform for PS4 is `src/egl/drivers/dri2/platform_orbis.c`.
  It registers a driver named `"zink"` and uses kopper to bridge to Vulkan.
- Zink is built as a Gallium driver (`-Dgallium-drivers=zink`).
- RADV is the only Vulkan driver (`-Dvulkan-drivers=amd`).
- There is no DRM, no `/dev/dri`, no libdrm on the console. The winsys
  (`ac_orbis_drm.c`) replaces `ac_linux_drm.c` and uses direct memory
  allocation and `sceGnmSubmitCommandBuffers`.
- Presentation goes through `wsi_orbis.c`, which calls
  `sceVideoOutRegisterBuffers` and `sceVideoOutSubmitFlip`.
- The scan-out format is fixed to `ORBIS_VIDEO_OUT_PIXEL_FORMAT_A8B8G8R8_SRGB`
  (RGBA8). BGRA configs are not exposed.

Note: "OpenGL 4.6" is what Mesa/Zink reports and what the love-ps4 README
states. Hardware validation of OpenGL 4.6 on firmware 6.72 has not been
performed in this project. [Evidence: README + source; not runtime-verified]

### 3.2 Why Zink and RADV are both required

- Zink translates OpenGL calls into Vulkan. Kodi's renderer is OpenGL-based;
  Mesa's OpenGL implementation on this platform is Zink.
- RADV is the only Vulkan driver that runs on the PS4's AMD Liverpool/Gladius
  GPU. There is no alternative Vulkan driver in this ecosystem.
- Without RADV, Zink has no Vulkan device to target. Without Zink, OpenGL
  applications have no OpenGL implementation (the only other path is Piglet,
  which is GLES 2.0 only and needs precompiled PSSL shaders).
- Therefore both are genuinely required for the OpenGL 4.6 path. There is no
  simpler Mesa configuration that provides OpenGL on this hardware.

### 3.3 Alternative configurations considered

| Configuration | Feasibility | Notes |
|---|---|---|
| Mesa OpenGL via Zink/RADV | Feasible (source evidence) | Full OpenGL 4.6, runtime GLSL, proven present path |
| Piglet (libScePigletv2VSH) | Limited | GLES 2.0 only, needs PSSL shader binaries, no runtime GLSL compile |
| GNM direct (OpenGNM) | Feasible but complex | Needs PSBC shader compiler, manual PM4, no OpenGL API |
| llvmpipe (software) | Not viable | Too slow for 1080p, no PS4 port exists |

Conclusion: Zink/RADV is the only path that gives Kodi a working OpenGL 4.6
context with runtime GLSL compilation. Piglet cannot run Kodi's 37 shaders.

## 4. Inspected repositories

| Repository | Commit | Purpose |
|---|---|---|
| `tomasmorello/love-ps4` | `49a36cc40e4cf9c3bdcd6b78f9b6535fab98a5f0` | LÖVE 11.5 port using Mesa/Zink/RADV |
| `orbis-ports/mesa-ps4` | branch `orbis` | Mesa fork for PS4 |
| `orbis-ports/ps4-mesa-docs` | main | Port record and research |
| `orbis-ports/orbis-porting-kit` | main | SDK bundle, examples, build scripts |
| `orbis-ports/orbis-compat` | master | Platform overlay |
| `orbis-ports/SDL2` | `8967814a1e2c1a7ffd9da5c3eb8ffbeec4aed81a` | SDL2 PS4 backend |

## 5. love-ps4 inspection (Part 1 answers)

### 5.1 Exact Mesa components used

From `love-ps4/love-ps4/CMakeLists.txt` and `patches/TREES`:

- Mesa 26.3.0-devel (`orbis-mesa-1a59cc147b54`), branch `orbis`.
- Zink Gallium driver (`-Dgallium-drivers=zink`).
- RADV Vulkan driver (`-Dvulkan-drivers=amd`).
- EGL (`-Degl=enabled`).
- GLES 1 and GLES 2 (`-Dgles1=enabled -Dgles2=enabled`).
- OpenGL (`-Dopengl=true`).
- Zlib from Mesa's own wrap (`subprojects/zlib-*/libz.a`), for shader cache.
- Khronos headers (Apache-2.0) bundled in Mesa.

Archives linked (from CMakeLists.txt):

```
src/egl/libEGL.a
src/mesa/glapi/es2api/libGLESv2.a
src/mesa/glapi/es1api/libGLESv1_CM.a
src/gallium/targets/dri/libgallium-*.a
src/amd/vulkan/libvulkan_radeon.a   (whole-archive)
subprojects/zlib-*/libz.a
```

### 5.2 Rendering path

Mesa -> Zink -> RADV. Confirmed by:
- `platform_orbis.c`: `dri2_dpy->driver_name = strdup("zink")`.
- CMakeLists: links zink gallium + RADV vulkan + EGL.
- README: "OpenGL 4.6 Core through Mesa (zink on RADV)".

### 5.3 Vulkan and PS4 GPU initialization

- No DRM. `fd_render_gpu = -1`, `fd_display_gpu = -1`.
- RADV enumerates a single physical device: "PlayStation 4 Liverpool (RADV ORBIS)".
- Device info comes from `ac_orbis_drm.c`, which reports `radeon_info` matching
  Bonaire (GFX7) on all 164 fields (confirmed by host-orbis probe).
- The winsys allocates direct memory (ONION arena) via `sceKernelAllocateDirectMemory`
  and `sceKernelMapDirectMemory`.
- Submit goes through `sceGnmSubmitCommandBuffers` (called from ac_orbis_drm.c).

### 5.4 OpenGL contexts and surfaces

- EGL display created via `eglGetDisplay(EGL_DEFAULT_DISPLAY)`.
- Surface created with `eglCreateWindowSurface` (native window token = any non-zero
  value, conventionally `(EGLNativeWindowType)1`).
- Context created with `eglCreateContext`.
- Swap interval pinned at 1 (vsync). `eglSwapInterval` cannot change it.
- Scan-out size default 1920x1080 (override via `ORBIS_EGL_MODE=WxH`).

### 5.5 Runtime GLSL compilation

- GLSL is compiled at runtime by Mesa's GLSL compiler (part of Mesa source).
- Compiled shaders are cached on disk at `/data/love/cache` (configurable via
  `MESA_SHADER_CACHE_DIR`).
- Cache can be disabled with `MESA_SHADER_CACHE_DISABLE=true`.
- This is the key advantage over Piglet (which needs precompiled PSSL).

### 5.6 PS4-specific libraries and system interfaces

Required Sony system libraries:
- `libSceGnmDriver` (GNM submit, GPU info)
- `libSceVideoOut` (display, flip)
- `libSceKernel` (direct memory, sleep, debug output)
- `libSceSysmodule` (module loading)
- `libScePad` (input, if used)
- `libSceUserService` (user, if used)
- `libSceAudioOut` (audio, if used)
- `libSceNet` (networking, if used)

Orbis-compat overlay provides:
- libc shims (pthread, semaphores, thread_local, realloc)
- Vulkan loader shim
- Console logging (`ps4_app_init`, `ps4_log`)
- Large heap support (`orbis_bigheap.c`)

### 5.7 OpenOrbis vs built from source

- OpenOrbis PS4 Toolchain v0.5.4 provides: clang 18, ld.lld 18, `link.x`,
  `crt1.o`, import stubs, `create-fself`, `create-gp4`, `PkgTool.Core`,
  support modules (`libc.prx`, `libSceFios2.prx`, `right.sprx`).
- Mesa, Zink, RADV, zlib, SDL2, FreeType, etc. are built from source via
  `build-from-scratch.sh`.
- orbis-compat and orbis-porting-kit are separate repositories providing
  platform corrections and build scripts.

### 5.8 Minimum memory configuration and allocation strategy

From `ac_orbis_drm.c` and project documentation:

- RADV takes an ONION arena of direct memory (`ORBIS_ARENA_MIB`, default 1024).
- Images and device-local buffers go to GARLIC memory, allocated separately,
  outside the arena, costing direct memory on top.
- The arena is requested from a ladder: 1024, 512, 256, 128 MiB (or
  `ORBIS_ARENA_MIB` override).
- `sceKernelAvailableDirectMemorySize` returns the largest free block, not total.
- The arena limit is between 536 MB (survived) and 646 MB (lost) for some
  configurations. [Evidence: 9.00-era ps4-mesa-docs; unverified on 6.72]
- `ORBIS_VRAM_GARLIC=0` keeps everything in the arena (slower GPU).
- For a minimal diagnostic, 256-512 MiB arena should suffice. [Estimate; needs
  6.72 validation.]

### 5.9 Firmware-specific dependencies

- `ac_drm_query_firmware_version` returns 0 on gfx7 (Liverpool). All consumers
  are gated on GFX8 or later, so firmware version is inert on this generation.
- `sceKernelUsleep`, `sceKernelAllocateDirectMemory`, `sceKernelMapDirectMemory`,
  `sceKernelDebugOutText`, `sceGnmSubmitCommandBuffers`, `sceVideoOut*` are
  standard PS4 system calls; their availability on 6.72 is assumed from source
  and from OpenOrbis headers, not confirmed by a 6.72 Mesa run.
  [Evidence: source-code inspection + OpenOrbis docs; not runtime-verified on 6.72]
- No firmware-specific register sequences or init are needed for the Mesa path
  (unlike GNM direct, which needs firmware-captured init sequences).
  [Evidence: source-code inspection; not runtime-verified on 6.72]

### 5.10 Exact build procedure

From `build-from-scratch.sh` and `build.sh`:

1. Install OpenOrbis PS4 Toolchain v0.5.4 (`toolchain-llvm-18.tar.gz`).
2. Install orbis-sdk-v1 bundle (or orbis-compat + orbis-porting-kit + Mesa).
3. Install nix (for build dependencies: `nix develop nixpkgs#mesa`).
4. Clone mesa-ps4 (branch `orbis`), orbis-compat, orbis-porting-kit.
5. Run `tools/restore-trees.sh` (third-party trees at pinned commits).
6. Build SDL2: `cmake -S SDL2/orbis -B build/sdl2 ...`.
7. Build deps: `deps/build-deps.sh` (Lua, ogg, vorbis, freetype, openal-soft).
8. Build LuaJIT: `deps/build-luajit.sh`.
9. Build Mesa: `ps4/build.sh` (or `build-support/orbis/build.sh`).
10. Build LÖVE: `cmake -S love-ps4 -B build/love ...` with toolchain file.
11. Package: `tools/release.sh X.Y.Z`.

Host: macOS arm64 (tested) or Linux with nix. Not tested on Debian/WSL in this
project's environment.

## 6. Dependency inventory

| Component | Version/Commit | License | Source |
|---|---|---|---|
| OpenOrbis toolchain | v0.5.4 | GPL-3.0 (toolchain repo) | GitHub release |
| orbis-compat | 3140784 | MIT | orbis-ports |
| orbis-porting-kit | orbis-sdk-v1 | MIT | orbis-ports |
| Mesa (mesa-ps4) | orbis-mesa-1a59cc147b54, 26.3.0-devel | MIT | orbis-ports |
| Zink | (in Mesa) | MIT | (in Mesa) |
| RADV | (in Mesa) | MIT | (in Mesa) |
| SDL2 (orbis-ports) | 8967814 | zlib | orbis-ports |
| LuaJIT | c6ffc14 | MIT | LuaJIT |
| FreeType | 42608f7 | FTL | FreeType |
| libogg | e1774cd | BSD-3 | Xiph |
| libvorbis | 0657aee | BSD-3 | Xiph |
| zlib | 51b7f2a | zlib | madler |
| openal-soft | d3875f3 | LGPL-2.1+ | kcat |
| LÖVE | 6eb8d54 | zlib | love2d |
| Khronos headers | (in Mesa) | Apache-2.0 | Khronos |
| musl (OpenOrbis fork) | (in toolchain) | MIT | OpenOrbis |
| LLVM libc++/abi | 11 | Apache-2.0 WITH LLVM-exception | LLVM |

## 7. Build instructions (summary)

Prerequisites:
- OpenOrbis PS4 Toolchain v0.5.4.
- orbis-sdk-v1 bundle (or equivalent).
- nix with `nix develop nixpkgs#mesa`.
- clang 18, lld 18, cmake, ninja, python3, bash 5.

Steps (condensed):
```
export ORBIS_SDK_BUNDLE=/path/to/orbis-sdk-v1
. $ORBIS_SDK_BUNDLE/env.sh
git clone https://github.com/orbis-ports/mesa-ps4
cd mesa-ps4 && git checkout orbis
./ps4/build.sh --host-too   # builds driver + host probes
```

Then link against the produced archives in a CMake project (see
`love-ps4/love-ps4/CMakeLists.txt` for the exact link line).

Note: This build path requires nix and the SDK bundle, which are not present
in the Freebuff VM used for this repository. Therefore no build was performed
here.

## 8. Minimum viable component list

### Mandatory for a diagnostic application

| Component | Why mandatory |
|---|---|
| OpenOrbis toolchain (clang, ld.lld, link.x, crt1.o, PkgTool) | Build and package |
| orbis-compat (libc shims, logging) | Platform corrections, required for link |
| Mesa EGL (platform_orbis) | OpenGL context creation |
| Zink (Gallium) | OpenGL to Vulkan translation |
| RADV (libvulkan_radeon) | GPU driver |
| Mesa GLSL compiler | Runtime shader compilation |
| wsi_orbis | Presentation (sceVideoOut flip) |
| libSceGnmDriver | GPU submit |
| libSceVideoOut | Display |
| libSceKernel | Memory, sleep, debug |
| libSceSysmodule | Module loading |

### Optional

| Component | When needed |
|---|---|
| SDL2 | If using SDL for window/input (not needed for minimal EGL) |
| FreeType | Text rendering |
| Shader disk cache (zlib) | Performance (second-run compile skip) |
| OpenAL | Audio |
| libScePad | Controller input |
| libSceAudioOut | Audio output |
| libSceNet | Networking |

### Not needed for minimal diagnostic

- GNM direct (OpenGNM)
- PSBC shader compiler
- Piglet
- SDL2 (can use raw EGL + sceVideoOut)

## 9. Firmware 6.72 compatibility analysis

### 9.1 Classification methodology

Each finding is classified as:
- **Confirmed on 6.72**: direct evidence on the target firmware.
- **Confirmed on other firmware**: evidence on 9.00 or other.
- **Source-code evidence, no hardware confirmation**: code exists and builds,
  but no console test on 6.72.
- **Unknown/unresolved**: no evidence either way.

### 9.2 Component matrix

| Component | Status | Evidence | Notes |
|---|---|---|---|
| OpenOrbis toolchain v0.5.4 | Confirmed on 6.72 | Main app, Stage B, Stage C built and run | Project's own console tests |
| libSceVideoOut | Confirmed on 6.72 | Stage B console test | CPU framebuffer, flip works |
| libSceGnmDriver | Source-code evidence | OpenGNM uses it; no Mesa test on 6.72 | Standard system lib |
| sceKernelAllocateDirectMemory | Source-code evidence | Used by Stage D (GNM); no Mesa test | Standard kernel API |
| sceKernelMapDirectMemory | Source-code evidence | Same as above | Standard kernel API |
| sceKernelUsleep | Source-code evidence | Used in ac_orbis_drm.c | Standard kernel API |
| sceGnmSubmitCommandBuffers | Source-code evidence | Used in ac_orbis_drm.c | Standard system lib |
| Mesa EGL (platform_orbis) | Source-code evidence, no hardware confirmation | Builds for x86_64-pc-freebsd12-elf; no console test on 6.72 | Needs full build + PKG |
| Zink | Source-code evidence | Part of Mesa build | No standalone test |
| RADV | Source-code evidence | Builds; host-orbis probe passes; no console test on 6.72 | Console tests on 9.00 by port author |
| wsi_orbis (sceVideoOut flip) | Source-code evidence | Builds; OpenGothic/RetroArch present on console (firmware unknown) | No 6.72 confirmation |
| Shader cache (disk) | Source-code evidence | Used by love-ps4 on console (firmware unknown) | No 6.72 confirmation |
| Runtime GLSL compile | Source-code evidence | Mesa compiler; no PS4 test on 6.72 | Standard Mesa feature |
| ORBIS_ARENA_MIB memory | Source-code evidence | Ladder tested on 9.00 (536-646 MB limit) | 6.72 untested |
| libScePad | Confirmed on 6.72 | Main app console test | Stage C also uses it |

### 9.3 Key risk areas for 6.72

1. **Direct memory allocation limits**: The arena ladder (1024/512/256/128 MiB) was
   tested on firmware 9.00. On 6.72, the maximum allocatable direct memory may
   differ. The `ORBIS_ARENA_MIB` override allows experimentation.

2. **GPU submit behavior**: `sceGnmSubmitCommandBuffers` behavior may vary by
   firmware. Stage D's EOP label sync issue (label stays 9) is unresolved and
   may be firmware-related.

3. **wsi_orbis presentation**: The flip sequence (`sceVideoOutSubmitFlip`) was
   proven on 9.00. On 6.72, the same sequence should work (standard API), but
   this is unverified.

4. **Memory layout**: The VA window (0x200000 to 0x400000000) and page size
   (4096 assumed) may differ on 6.72. The code queries page size at runtime.

5. **OpenOrbis v0.5.4 on 6.72**: Already confirmed by this project's own
   console tests (main app, Stage B).

### 9.4 What is NOT confirmed on 6.72

- Any Mesa/Zink/RADV code running on 6.72.
- Any OpenGL context created via Mesa on 6.72.
- Any shader compiled at runtime on 6.72.
- Any frame presented via wsi_orbis on 6.72.
- The maximum allocatable direct memory on 6.72.

## 10. Memory considerations

### 10.1 Arena allocation

- RADV requests an ONION arena of direct memory at device creation.
- Default ladder: 1024, 512, 256, 128 MiB (tries largest first).
- Override with `ORBIS_ARENA_MIB=<n>`.
- Images and device-local buffers use GARLIC memory outside the arena.

### 10.2 Direct memory budget on PS4

- PS4 base has ~4.5 GB direct memory available to applications (with proper
  package metadata).
- RADV takes ~1 GB (arena) + hundreds of MiB (GARLIC images).
- Kodi will need additional memory for video buffers, audio, networking.
- For a minimal diagnostic, 256-512 MiB arena is recommended.
  [Estimate; needs 6.72 validation. Memory limit data (536-646 MB) is from
  9.00, unverified on 6.72.]

### 10.3 Known memory issues

- `sceKernelAvailableDirectMemorySize` returns largest free block, not total.
- Arena limit between 536-646 MB in some configurations (from ps4-mesa-docs).
- Over-large requests can freeze the console.
- GARLIC memory costs direct memory on top of the arena.

## 11. Known technical risks

1. **Build complexity**: Requires nix, SDK bundle, multiple repositories. Not
   reproducible in the current Freebuff VM without significant setup.

2. **No 6.72 hardware validation**: All Mesa evidence is on 9.00 or unknown
   firmware. The user must test on their console.

3. **Memory pressure**: RADV's arena + GARLIC + Kodi's own needs may exceed
   available direct memory.

4. **Shader cache**: Disk cache needs writable `/data/love/cache` (or
   configured path). Permissions and storage on 6.72 untested.

5. **Presentation format**: Fixed RGBA8 scan-out. Kodi's video output may need
   different formats.

6. **Performance**: Submission flattening to 2 MiB staging buffer (from
   orbis-win findings). May limit draw calls per frame.

7. **GPU hazards on GFX7**: Indirect draws with count buffer hang the GPU.
   Multiview + multisample halts CTS. Tile swizzle disabled (145 ms/frame cost).

8. **No DRM**: No standard Linux DRM interfaces. Custom winsys only.

9. **Firmware version inert**: On gfx7, firmware version reporting is zero and
   inert. Not a risk per se, but means firmware-specific workarounds are not
   triggered.

## 12. Proposed diagnostic stage design (Stage E)

### 12.1 Overview

A new isolated test application, separate from existing stages, that brings up
Mesa/Zink/RADV and reports each step. Proposed naming:

- TITLE_ID: `KODI00005`
- CONTENT_ID: `IV0000-KODI00005_00-KODIMESATEST00001`
- CATEGORY: `gd` (or `gde` if Piglet-style metadata needed; TBD)
- TITLE: "KodiPS4 Mesa Test"

### 12.2 Checkpoints (each reports real result)

| # | Checkpoint | Success criteria |
|---|---|---|
| 1 | Application entry | main() reached |
| 2 | VideoOut open | sceVideoOutOpen returns valid handle |
| 3 | CPU framebuffer setup | Direct memory allocated, buffers registered |
| 4 | CPU screen presented | First frame visible on TV |
| 5 | orbis-compat init | Logging and heap init succeed |
| 6 | Mesa EGL display | eglGetDisplay returns non-null |
| 7 | eglInitialize | Returns EGL_TRUE |
| 8 | eglBindAPI | Returns EGL_TRUE |
| 9 | eglChooseConfig | Returns at least one config |
| 10 | eglCreateWindowSurface | Returns non-null surface |
| 11 | eglCreateContext | Returns non-null context |
| 12 | eglMakeCurrent | Returns EGL_TRUE |
| 13 | GL version query | glGetString(GL_VERSION) returns string |
| 14 | GL renderer query | glGetString(GL_RENDERER) returns string |
| 15 | GLSL vertex shader compile | glCompileShader succeeds, status GL_TRUE |
| 16 | GLSL fragment shader compile | glCompileShader succeeds, status GL_TRUE |
| 17 | Program link | glLinkProgram succeeds, status GL_TRUE |
| 18 | Buffer allocation | glGenBuffers + glBufferData succeed |
| 19 | Triangle draw | glDrawArrays returns (command acceptance only; see section 19) |
| 20 | Texture upload | glTexImage2D succeeds |
| 21 | Textured quad draw | glDrawArrays returns (command acceptance only) |
| 22 | Frame present | `eglSwapBuffers` returns EGL_TRUE |
| 23 | Multi-frame present | N frames presented successfully, each verified by `glClientWaitSync` |

### 12.3 Failure handling

- On any failure, display the failed checkpoint number and error code on a
  CPU-rendered VideoOut screen (as Stage C does).
- Use bounded waits (no infinite loops).
- Log all steps to `/dev/klog` with prefix `stage-mesa:`.
- Idle (not crash) on failure so the user can read the screen.

### 12.4 Build approach

The diagnostic would reuse the project's existing build infrastructure:
- Same Makefile pattern as Stage D (GNM), with Mesa archives instead of OpenGNM.
- Source files in `app/src/stage_mesa.c` (new, isolated).
- Assets: simple vertex/fragment shaders (GLSL, compiled at runtime, no
  precompiled binaries needed).
- Support modules: same as other stages (libc.prx, libSceFios2.prx, right.sprx).

### 12.5 Implementation condition

The task instructions state: "Do not create the diagnostic application in this
task unless the investigation establishes a clear, reproducible build path and
the implementation can remain fully isolated from existing stages."

Assessment: The build path is clearly documented (orbis-porting-kit triangle
example, love-ps4 CMakeLists.txt). However:
- The build requires nix and the orbis-sdk bundle, which are not installed in
  the Freebuff VM.
- No Mesa archives have been built or verified in this environment.
- The implementation cannot be built or validated here.

Therefore, **no diagnostic application source is created in this task.** The
design above is proposed for a future task when the build environment is
available. The implementation should be explained and approved before any
source changes.

## 13. Kodi integration considerations (future, not now)

### 13.1 How Mesa backend connects to Kodi

Kodi has an OpenGL renderer (`CRenderSystemGL`) that uses standard OpenGL calls.
With Mesa/Zink/RADV providing OpenGL 4.6 on PS4:

- Kodi's renderer would work with minimal changes to GL calls.
- The platform layer (`xbmc/platform/ps4/`) would provide:
  - `CPlatformPS4`: initialization, memory, threading.
  - `CWinSystemPS4`: window system, EGL context, VideoOut surface.
  - `CRenderSystemGL`: reuse as-is (Mesa provides the GL).
  - `IAESinkPS4`: audio output via sceAudioOut or OpenAL.
  - `CDVDVideoCodecFFmpeg`: software decode (existing).
  - POSIX `IFile` + `libSceHttp` or libcurl backend.

### 13.2 Components that remain independent of renderer

| Component | Independence | Notes |
|---|---|---|
| VideoOut (sceVideoOut) | Independent | Used by wsi_orbis internally |
| DualShock 4 input (scePad) | Independent | SDL2 or raw scePad |
| Audio (sceAudioOut/OpenAL) | Independent | Not tied to graphics |
| Storage (USB, /data) | Independent | POSIX + sceFios2 |
| Networking (SMB, NFS, HTTP) | Independent | libcurl or libSceHttp |
| File access (POSIX) | Independent | musl libc |

### 13.3 Integration risks

- Kodi's 37 GLSL shaders need verification on Mesa's compiler (likely works,
  but untested).
- Kodi uses FBOs, VAOs, UBOs (GL 3.x features) - supported by GL 4.6.
- Kodi's `glReadPixels` usage needs testing.
- Memory budget: Kodi + RADV arena + video buffers may exceed available
  direct memory.

## 14. Verified facts vs assumptions

### Verified facts

- Mesa/Zink/RADV architecture is confirmed from source code (platform_orbis.c,
  CMakeLists.txt, build.sh, ac_orbis_drm.c).
- love-ps4 uses this architecture and reports OpenGL 4.6 on console.
- Build procedure is documented in build-from-scratch.sh and build.sh.
- Memory allocation strategy is documented in ac_orbis_drm.c.
- OpenOrbis v0.5.4 works on 6.72 (this project's own tests).
- Piglet is GLES 2.0 only and needs PSSL shaders (this project's Stage C).
- GNM direct needs PSBC compiler (this project's Stage D).

### Assumptions (not verified)

- Mesa/Zink/RADV works on firmware 6.72 (no direct evidence).
- The build succeeds on Debian/WSL (only tested on macOS).
- OpenGL 4.6 context creation works on 6.72.
- Runtime GLSL compilation works on 6.72.
- Frame presentation via wsi_orbis works on 6.72.
- Direct memory limits on 6.72 match those on 9.00.
- Kodi's shaders compile on Mesa's compiler.

### Unknowns

- Maximum allocatable direct memory on 6.72.
- Whether `sceGnmSubmitCommandBuffers` behaves identically on 6.72.
- Whether wsi_orbis flip sequence works on 6.72.
- Build reproducibility on Debian/WSL.
- Performance characteristics on 6.72 hardware.

## 15. Source repository and file references

### love-ps4
- `love-ps4/love-ps4/CMakeLists.txt` - build configuration, link line, memory
- `patches/TREES` - dependency commits
- `patches/love-11.5.diff` - platform patches (graphics, memory, env)
- `tools/build-from-scratch.sh` - build procedure
- `docs/release/INSTALL.md` - runtime variables
- `docs/release/THIRD_PARTY.md` - licensing
- `docs/release/CHANGELOG.md` - feature history

### mesa-ps4
- `src/egl/drivers/dri2/platform_orbis.c` - EGL platform, scan-out format
- `src/vulkan/wsi/wsi_orbis.c` - presentation (sceVideoOut flip)
- `src/amd/common/ac_orbis_drm.c` - winsys (memory, submit, VA window)
- `build-support/orbis/build.sh` - build procedure
- `build-support/orbis/README.md` - build status, memory notes
- `ps4/build.sh` - entry point

### orbis-porting-kit
- `examples/triangle/triangle.c` - minimal Vulkan triangle
- `examples/triangle/CMakeLists.txt` - build configuration
- `README.md` - bundle contents

### ps4-mesa-docs
- `docs/HANDOFF.md` - port record
- `docs/PLAN.md` - implementation plan
- `notes/` - radeon_info dumps, ac_drm surface lists

### This repository (KodiPS4)
- `docs/14-ps4-homebrew-research-and-kodi-roadmap.md` - previous research
- `app/Makefile` - build system (stages A-D)
- `app/src/stage_gnm.c` - Stage D (GNM direct)
- `app/README.md` - stage descriptions

## 16. Conclusion

### Is a minimal diagnostic build realistically achievable?

Yes, with caveats:
- The build path is well-documented and has been used successfully by
  love-ps4 and orbis-porting-kit's triangle example.
- The required components are identified and their licenses are compatible.
- The main obstacle is the build environment (nix + SDK bundle), which is not
  available in the current Freebuff VM.
- No hardware validation on 6.72 exists for any Mesa code.

### Recommended next steps

1. Set up the build environment (nix + orbis-sdk-v1 bundle) on a suitable
   host (macOS or Linux with nix).
2. Build mesa-ps4 and verify the archives link.
3. Build the orbis-porting-kit triangle example and confirm it presents on
   the user's console (firmware 6.72).
4. If the triangle works, proceed with Stage E (Mesa diagnostic) using the
   design in section 12.
5. If the triangle fails, investigate firmware-specific issues before
   proceeding.

### What was inspected

- love-ps4 source, build scripts, patches, dependencies, and documentation.
- mesa-ps4 source: platform_orbis.c, wsi_orbis.c, ac_orbis_drm.c, build.sh.
- orbis-porting-kit: triangle example, CMakeLists, README.
- ps4-mesa-docs: HANDOFF, PLAN, research notes.
- orbis-compat: README, status.

### What is actually known about Mesa/Zink/RADV on PS4

- The architecture is Mesa -> Zink -> RADV, confirmed from source.
- It provides OpenGL 4.6 with runtime GLSL compilation.
- It has been used by love-ps4, RetroArch, OpenGothic, Tempest on PS4.
- Build produces valid PS4 ELF and links successfully.
- Presentation works via sceVideoOut flip (proven on 9.00).

### What remains unverified on firmware 6.72

- All Mesa/Zink/RADV code execution on 6.72.
- OpenGL context creation on 6.72.
- Runtime GLSL compilation on 6.72.
- Frame presentation on 6.72.
- Direct memory limits on 6.72.

### Files changed

- `docs/15-mesa-ps4-feasibility-and-test-plan.md` (new).

### Commit hash

Historical commit information (not current HEAD):
- Original document introduction: `341102f` (7-char prefix; full SHA not captured).
- Previous major documentation revision: `147aad309a4acb259c305917c805be51d534a54d`.
- Audit revision 1: `9fa3144a91b47318bca3f6f72f2969148ee41176`.
- Audit revision 2: `0ef0ff1e892c517f4f76e29e69cd815f0540b761`.
- This document is the working copy; its commit is created by this update.

These are historical references. The current branch HEAD changes with each
commit; do not treat any of these as the live HEAD.

### Build and packaging validation

No build or packaging was performed. This is a documentation-only task.
No diagnostic application was created.

## 17. RADV submission and synchronization internals

Source: `orbis-ports/mesa-ps4/src/amd/common/ac_orbis_drm.c`.

### 17.1 How RADV submits command buffers

RADV calls `ac_drm_cs_submit_raw2()` (line ~9317). That function:

1. Takes `orbis_submit_lock`.
2. Allocates a fence ticket (`orbis_submit_seq_no++`).
3. Waits for a free fence command-buffer slot (bounded; `ORBIS_WAIT_CAP_NS` = 5 s).
4. Flattens RADV's chunks into one command buffer (`orbis_build_flat`).
5. Optionally prepends Sony's default hardware state (`ORBIS_INIT_HW_STATE`).
6. Calls `sceGnmFlushGarlic()` to drain write-combined memory.
7. Calls `sceGnmSubmitCommandBuffers(n_dcb, dcb, dcb_bytes, NULL, NULL)` (line ~10342).
8. Calls `sceGnmAreSubmitsAllowed()` (line ~10397) but does NOT call `sceGnmSubmitDone()`
   (the code explicitly sets `done = 0` and `skipped = true`).
9. Releases `orbis_submit_lock`.

The flattened buffer ends with two `IT_EVENT_WRITE_EOP` packets that write the
ticket value into `orbis_fence_label` (line ~10055 area).

### 17.2 How RADV determines GPU completion

RADV polls `orbis_fence_label`, which is a `volatile uint32_t *` pointing into the
first 4 bytes of the ONION arena (`orbis_arena_private`). Completion is determined
by signed comparison:

```c
const bool reached = (int32_t)(*orbis_fence_label - want) >= 0;
```

where `want` is the ticket value cast to uint32. This is in `ac_drm_cs_query_fence_status()`
(line ~10644) and `orbis_sync_reached()` (line ~5614).

### 17.3 Mechanism: EOP events, not interrupts

- RADV appends its own EOP (end-of-pipe) packets to every submission.
- Two EOP events are mandatory on GFX7 (Liverpool): the first drains engines
  (TCL1_ACTION_EN | TC_ACTION_EN), the second writes the ticket value.
- The EOP write targets `orbis_fence_label` in ONION memory.
- The CPU polls this label. No interrupt is used; `ORBIS_EOP_INT_SEL` is set to 2
  ("interrupt when data write is confirmed") but the code does not rely on an
  interrupt handler — it polls.
- `ac_orbis_wait_gpu_idle()` (line ~10655 area) waits for the label to reach
  the latest ticket.

### 17.4 Synchronization label allocation

- `orbis_fence_label` points to `orbis_arena_private` (the first 4 bytes of the
  ONION arena), set at line ~5375.
- `orbis_fence_scratch` points to `orbis_arena_private + 64`.
- `orbis_fence_cb` points to `orbis_arena_private + 16384` (ring of fence command
  buffers, 32 MiB total, `ORBIS_FENCE_CB_SLOTS` slots of `ORBIS_FENCE_CB_BYTES`).
- The label is initialized to 0 at arena setup.
- Tickets are monotonic (`orbis_submit_seq_no++`), starting from 0.

### 17.5 Memory type and cache/coherency settings

- The arena is allocated with `sceKernelAllocateDirectMemory(..., ORBIS_KERNEL_WB_ONION, ...)`
  (line ~3220). WB_ONION means write-back, cached, coherent for both CPU and GPU.
- `ORBIS_DIRECT_ALIGN` = 0x200000 (2 MiB).
- The fence label is in WB_ONION memory: CPU-cached and GPU-coherent on the
  firmware versions where this has been observed. Whether WB_ONION coherency
  behaves identically on 6.72 is unverified. [Source-code evidence; not
  runtime-verified on 6.72]
- Before submit, `sceGnmFlushGarlic()` is called to drain write-combined memory.
- `__builtin_ia32_sfence()` is emitted before submit (line ~9739) to drain
  CPU store buffers.
- VRAM-domain BOs can be re-backed with GARLIC memory (write-combined), but
  the fence label itself stays in ONION.

### 17.6 Cache invalidation/flush

- `sceGnmFlushGarlic()` before every submit (line ~10339).
- `__builtin_ia32_sfence()` before every submit (line ~9739).
- EOP packet includes `ORBIS_EV_CACHE_FLUSH_AND_INV_TS` (cache flush and
  invalidate timestamp) in the first EOP event.
- `TCL1_ACTION_EN | TC_ACTION_EN` in the first EOP (drain engines).
- No explicit CPU cache invalidate (no `sceKernelDcacheInvalidateRange` or
  similar) — the ONION bus is coherent by design.

### 17.7 Comparison with Stage D

| Aspect | Stage D (app/src/stage_gnm.c) | RADV (ac_orbis_drm.c) |
|---|---|---|
| Submit API | `sceGnmSubmitCommandBuffers` | `sceGnmSubmitCommandBuffers` |
| Sync mechanism | EOP event writing to a label, CPU polls | EOP event writing to a label, CPU polls |
| Label memory | `ORBIS_KERNEL_WC_GARLIC` (write-combined) | `ORBIS_KERNEL_WB_ONION` (cached, coherent) |
| Label type | `uint64_t *` | `volatile uint32_t *` |
| EOP data select | `GNM_DATA_SEL_SEND_DATA64` (64-bit) | `ORBIS_EOP_DATA_SEL_32BIT` (32-bit) |
| EOP count | 1 | 2 (first drains engines, second writes label) |
| Cache flush in EOP | `GNM_CACHE_FLUSH_TS` | `ORBIS_EV_CACHE_FLUSH_AND_INV_TS` |
| sceGnmSubmitDone | Called (after present) | NOT called (explicitly skipped) |
| sceGnmFlushGarlic | Not called | Called before every submit |
| CPU fence (sfence) | Not called | `__builtin_ia32_sfence()` before submit |
| Wait bound | 5 seconds (process time counter) | 5 seconds (`ORBIS_WAIT_CAP_NS`) |
| Poll yield | Busy spin | `sceKernelUsleep(50)` via `orbis_poll_pause()` |
| Memory coherency | WC_GARLIC (not CPU-coherent) | WB_ONION (CPU-coherent) |

### 17.8 Is RADV's path demonstrably different?

Yes, in three key ways:

1. **Memory type**: RADV uses WB_ONION (cached, coherent) for the fence label.
   Stage D uses WC_GARLIC (write-combined, not CPU-coherent). This is the most
   significant difference. On WC memory, CPU reads may return stale data unless
   an explicit cache invalidate or flush is performed. WB_ONION memory is
   coherent by design.

2. **EOP count**: RADV uses two EOP events (first drains engines, second writes).
   Stage D uses one EOP. The first EOP's `TCL1_ACTION_EN | TC_ACTION_EN` ensures
   the GPU's caches are flushed before the write, which may be necessary on
   some configurations.

3. **Flush operations**: RADV calls `sceGnmFlushGarlic()` and `__builtin_ia32_sfence()`
   before every submit. Stage D does neither.

### 17.9 Could Stage D's failure also affect RADV?

Hypothesis: Stage D's label stays at 9 (initial value) because the GPU's EOP
write does not reach CPU-visible memory. The memory type difference (WC_GARLIC
vs WB_ONION) is a plausible cause: on write-combined memory, the GPU's write
may not be visible to the CPU without an explicit cache operation.

RADV uses WB_ONION (coherent) memory, so this specific failure mode is less
likely. However:

- RADV's EOP write still depends on the GPU actually executing the command buffer
  and reaching the EOP packet. If the GPU hangs before the EOP, the label never
  updates (same as Stage D).
- RADV's two-EOP sequence and cache flush may help, but this is unverified on 6.72.
- RADV has been observed working on firmware 9.00 (by the port author), but
  not on 6.72.

Conclusion: RADV's synchronization path is structurally different from Stage D
in ways that plausibly avoid Stage D's specific failure mode (WC memory
coherency). However, this is a hypothesis, not proof. The same underlying GPU
submit behavior (`sceGnmSubmitCommandBuffers`) is used by both, and firmware
6.72 behavior is unverified for both.

### 17.10 Firmware-specific assumptions in RADV

- `ac_drm_query_firmware_version` returns 0 on gfx7 (Liverpool). All consumers
  are gated on GFX8+, so firmware version is inert on this generation.
- `sceKernelUsleep`, `sceKernelAllocateDirectMemory`, `sceKernelMapDirectMemory`,
  `sceGnmSubmitCommandBuffers` are standard PS4 system calls. Their availability
  on 6.72 is assumed from OpenOrbis headers and source, not confirmed by a 6.72
  Mesa run. [Source-code evidence; not runtime-verified on 6.72]
- No firmware-specific register sequences or init are needed for the Mesa path
  (unlike GNM direct, which needs firmware-captured init sequences).
  [Source-code evidence; not runtime-verified on 6.72]
- The port author tested on firmware 9.00; 6.72 is untested.

### 17.11 Evidence for successful synchronization on real hardware

- The port author reports successful rendering (OpenGothic, RetroArch) on PS4
  hardware, but the firmware version is not specified in the public docs.
- The `ps4-mesa-docs` repository contains radeon_info dumps from "console"
  but does not specify firmware version.
- No explicit statement of firmware 6.72 + RADV success exists in any inspected
  source or documentation.

## 17b. Public OpenGL synchronization APIs available to a diagnostic

Source: Mesa main (`src/mesa/main/syncobj.c`), Zink (`src/gallium/drivers/zink/zink_fence.c`,
`zink_screen.c`), and RADV sync provider (`ac_orbis_drm.c`).

### 17b.1 Supported APIs

- `glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0)` — creates a GL sync object.
  Implemented in Mesa (`_mesa_FenceSync`).
- `glClientWaitSync(sync, flags, timeout)` — waits with a finite timeout.
  Implemented in Mesa (`_mesa_ClientWaitSync`).
- `glFinish()` — blocks until all commands complete.

### 17b.2 Implementation path and timeout propagation

- Mesa `client_wait_sync` (src/mesa/main/syncobj.c) calls
  `screen->fence_finish(screen, pipe, fence, timeout)` with the GL timeout.
- Zink `fence_finish` (zink_fence.c) calls `fence_wait()`, which may first
  wait on `bs->flush_completed` (threaded submit) and `tc_fence_finish`
  (threaded context), then calls `zink_screen_timeline_wait(screen, batch_id, timeout)`.
- `zink_screen_timeline_wait` (zink_screen.c) calls `vkWaitSemaphores(dev, &wi, timeout)`.
- RADV implements `vkWaitSemaphores` via `orbis_sync_wait`, which uses the
  provided timeout as an absolute deadline (`os_time_get_absolute_timeout`).

Timeout propagation caveats:
- The GL timeout is passed through, but intermediate waits (threaded submit
  flush_completed, threaded context fence) consume time before the final
  RADV wait. Those waits use the same absolute deadline or the original
  duration; the final RADV wait may therefore extend the total beyond the
  requested GL timeout. The end-to-end wait is not strictly bounded by the
  GL timeout alone.
- `ORBIS_WAIT_CAP_NS` (5 s) applies to fence command-buffer slot waits, not
  to the sync wait. It is not the effective upper bound for `glClientWaitSync`.
- No finite end-to-end upper bound is established: the intermediate waits
  are not independently proven to be bounded.
- `orbis_sync_wait` can return `GL_TIMEOUT_EXPIRED` correctly when the
  deadline passes without the label reaching the ticket.
- `glFinish` blocks indefinitely (no timeout parameter) and should not be
  used for bounded diagnostics.

Conclusion: `glClientWaitSync` is supported and uses a propagated timeout,
but the end-to-end wait is not strictly bounded by the GL timeout due to
intermediate waits. A timeout requested through `glClientWaitSync` cannot be
relied on as a strict end-to-end deadline.

### 17b.3 Proposed bounded sequence

1. Submit drawing commands (`glDrawArrays`).
2. Create sync: `sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0)`.
3. Flush: `glFlush()` (ensures commands are submitted to the GPU).
4. Wait: `status = glClientWaitSync(sync, GL_SYNC_FLUSH_COMMANDS_BIT, timeout_ns)`.
5. Check: `status == GL_ALREADY_SIGNALED` or `GL_CONDITION_SATISFIED` means
   GPU completion; `GL_TIMEOUT_EXPIRED` means not yet; `GL_WAIT_FAILED` means error.
6. Delete: `glDeleteSync(sync)`.
7. Only then report GPU completion.

### 17b.4 eglSwapBuffers synchronization

`eglSwapBuffers` submits the frame for presentation via wsi_orbis. It waits
for a flip slot (bounded by `WSI_ORBIS_THROTTLE_NS`). It does not guarantee
GPU completion of all prior commands; `glFinish` or `glClientWaitSync` is
still needed for GPU-completion verification.

### 17b.5 Limitations

- Timeout values are in nanoseconds; use `sceKernelGetProcessTimeCounter` or
  `os_time_get_absolute_timeout` for conversion.
- `glFinish` blocks indefinitely; prefer `glClientWaitSync` with a finite
  timeout for diagnostics.
- The end-to-end wait of `glClientWaitSync` is not strictly bounded by the GL
  timeout (see 17b.2). Use a timeout shorter than the desired maximum.
- These APIs are source-verified, not hardware-verified on 6.72.
- The diagnostic must not read RADV's private `orbis_fence_label`; it must use
  `glClientWaitSync` and related public OpenGL APIs only.

## 18. VideoOut ownership and recovery design for Stage E

### 18.1 Problem

Stage C and Stage D use CPU-rendered VideoOut for diagnostics. Mesa (via wsi_orbis)
also uses sceVideoOut for presentation. Both cannot own the same VideoOut handle
simultaneously.

### 18.2 wsi_orbis VideoOut usage

From `platform_orbis.c` and `wsi_orbis.c`:
- wsi_orbis opens its own VideoOut handle internally, in
  `wsi_orbis_scanout_create()` (src/vulkan/wsi/wsi_orbis.c), called when the
  swapchain is created.
- It registers its own buffers (`sceVideoOutRegisterBuffers`).
- It submits flips (`sceVideoOutSubmitFlip`).
- The application does not directly control the VideoOut handle when using Mesa.

### 18.3 Safe ownership transition (corrected)

Source finding: `platform_orbis.c` states that sceVideoOutOpen is called by
wsi_orbis "after this point" (i.e. after eglCreateWindowSurface), when the
swapchain appears. Therefore the CPU VideoOut handle can remain open during:
- `eglGetDisplay`
- `eglInitialize`
- `eglBindAPI`
- `eglChooseConfig`
- `eglCreateWindowSurface`

The earliest operation that requires releasing the CPU VideoOut handle is
swapchain creation, which happens at the first `eglSwapBuffers`. Source
inspection of kopper shows swapchain creation occurs in the present path
(`kopperSwapBuffersWithDamage` → `dri_flush` → WSI present), not in
`eglMakeCurrent` or surface creation. Therefore `eglMakeCurrent` does not
trigger `wsi_orbis_scanout_create`. At the first present, wsi_orbis calls
`sceVideoOutOpen`.

Corrected sequence for Stage E:

1. **Before first present**: Application owns VideoOut. CPU diagnostic screen
   is active. All checkpoints 1-12 (including EGL init and surface creation)
   can run with CPU VideoOut still open.

2. **At first eglSwapBuffers**: wsi_orbis opens its own VideoOut handle.
   The application must release its CPU VideoOut handle before this call, or
   accept that two handles may be open. Source evidence does not confirm
   whether two handles are allowed or prohibited on 6.72.

   Recommendation: close the CPU VideoOut handle immediately before the first
   `eglSwapBuffers`. The last CPU-rendered frame remains on screen (frozen)
   until Mesa presents its first frame.

3. **On failure before first present**: CPU screen is still available; report
   the failed checkpoint on the CPU screen.

4. **On failure after first present**: Mesa owns VideoOut. Recovery requires
   destroying the EGL surface/context and terminating EGL (see section 18.6).

5. **After Mesa init succeeds**: Mesa owns presentation. CPU diagnostics are
   no longer available unless recovery is performed.

### 18.4 Buffer registration

- wsi_orbis registers its own buffers. The application must not register
  additional buffers on the same handle.
- If the application wants CPU diagnostics after Mesa init, it must use a
  separate VideoOut handle (if available) or re-init after Mesa shutdown.

### 18.5 Recovery design (corrected)

- **Checkpoint 1-12 (pre-swapchain)**: CPU VideoOut stays open through EGL
  initialization and window-surface creation. On failure, report on the CPU
  screen and keep it visible for 90 seconds.
- **Checkpoint 13-22 (pre-present and present)**: CPU VideoOut must be released
  before the first `eglSwapBuffers` (the operation that triggers swapchain
  creation in `wsi_orbis_scanout_create`). On failure before release, report on
  the CPU screen. On failure after release, use the recovery sequence in 18.6.
- **Checkpoint 23 (multi-frame)**: Mesa owns display. On failure, attempt
  recovery (18.6); if recovery fails, log to /dev/klog and idle.

### 18.6 Post-EGL failure recovery

Investigation of wsi_orbis cleanup paths:
- `wsi_orbis_scanout_destroy()` (src/vulkan/wsi/wsi_orbis.c) drains pending
  flips (bounded, 2 s), then releases buffers and frees the scanout.
- EGL surface destruction calls into the DRI layer, which destroys the
  swapchain, which calls wsi_orbis_scanout_destroy.
- EGL context destruction and eglTerminate release Mesa resources.

Whether the application can safely re-open VideoOut and resume CPU diagnostics
after EGL termination depends on whether sceVideoOutClose fully releases the
handle and whether the display controller stops scanning. Source evidence does
not confirm this. The wsi_orbis code calls sceVideoOutClose but notes it has
"never been measured" whether it is synchronous.

Assessment: recovery is plausible but not proven. Recommended approach:
1. On post-EGL failure, call eglDestroySurface, eglDestroyContext, eglTerminate.
2. Call wsi_orbis_scanout_destroy (via swapchain destruction).
3. Attempt sceVideoOutOpen again.
4. If successful, re-register CPU buffers and resume CPU error reporting.
5. If any step fails, log to /dev/klog and idle (fallback).

The diagnostic must not leave the user with a blank screen if recovery succeeds.
If recovery fails, /dev/klog is the fallback.

### 18.7 Can CPU diagnostics and Mesa presentation coexist?

No, not on the same VideoOut handle. wsi_orbis opens its own handle internally.
The application must release its handle before the first present and cannot share
the handle with Mesa.

A safe design: show pre-present checkpoints on CPU screen, release VideoOut
before first present, use Mesa for post-present reporting, and attempt recovery
on failure (section 18.6).

## 19. Corrected diagnostic success criteria

A successful `glDrawArrays` call does NOT prove that a frame was rendered by the
GPU and displayed. The following separate checkpoints are required:

| Checkpoint | What it proves | How to verify |
|---|---|---|
| Command acceptance | The GL call was accepted by the driver | Return value / no GL error |
| GPU completion | The GPU finished executing the commands | `glClientWaitSync` returns `GL_ALREADY_SIGNALED` or `GL_CONDITION_SATISFIED` |
| Frame presentation | The frame was submitted to the display | `eglSwapBuffers` returned EGL_TRUE |
| Visible output | A frame appeared on the TV | User observation (or flip status) |

Additional required checks:
- `glGetError()` after each GL call.
- `glGetShaderiv(GL_COMPILE_STATUS)` after shader compilation.
- `glGetProgramiv(GL_LINK_STATUS)` after program linking.
- `glClientWaitSync` with a finite timeout after draw (not just `glDrawArrays` return).
- `eglSwapBuffers` return value.
- Flip status via `sceVideoOutGetFlipStatus` (if accessible) or user observation.

Bounded synchronization strategy:
- Use finite timeouts for every API that exposes a timeout parameter.
- Do not claim a strict five-second end-to-end bound for `glClientWaitSync`.
- Intermediate driver waits may extend the total duration beyond the requested
  timeout.
- Do not use `glFinish()` in the diagnostic; it has no timeout parameter.
- Use `sceKernelGetProcessTimeCounter` for timing (as Stage D does).
- No infinite loops. On timeout, report the GL sync status and exit.

## 20. Audit of technical claims in the document

### 20.1 Claims corrected

1. **"System API availability across firmware versions"** (section 5.9, 9.2):
   The claim that `sceKernelUsleep`, `sceKernelAllocateDirectMemory`, etc. are
   "standard system calls available across firmware versions" is source-code
   evidence only. No 6.72 testing has been performed for these in the Mesa
   context. Corrected: labeled as source-code evidence, not confirmed.

2. **"Mesa build path reproducible in current environment"** (section 7):
   The claim that build steps are reproducible is inaccurate for the Freebuff
   VM. The build requires nix and the orbis-sdk bundle, which are not installed.
   Corrected: explicitly states the build was not performed in this environment.

3. **"OpenGL 4.6 support and hardware validation"** (section 3.1):
   OpenGL 4.6 is what Mesa reports; hardware validation on 6.72 is absent.
   Corrected: labeled as source-code evidence / port author's report on 9.00.

4. **"Maximum direct-memory allocation"** (section 10.2):
   The 536-646 MB limit is from ps4-mesa-docs on 9.00. 6.72 limits are unknown.
   Corrected: labeled as "on 9.00, unverified on 6.72."

5. **"Memory requirements for minimal diagnostic"** (section 8):
   The 256-512 MiB recommendation is a guess based on 9.00 data. Corrected:
   labeled as estimate, needs 6.72 validation.

6. **"Licenses and compatibility"** (section 6):
   License information is from THIRD_PARTY.md and is accurate. No change needed.

7. **"Successful draw call proves GPU rendering"** (section 12.2):
   The checkpoint table described GL calls as success criteria without
   distinguishing command acceptance from GPU completion. Corrected in section 19.
   GPU completion must be verified via public GL sync APIs, not private RADV
   fence labels.

8. **Commit hash** (section 16): Corrected to show historical revisions
   `341102f`, `147aad3...`, `9fa3144...`, `0ef0ff1...`.

9. **"VideoOut must close before EGL init"** (sections 18.3, 18.5):
   Corrected: CPU VideoOut can remain open through EGL init and surface
   creation; release is required only before the first `eglSwapBuffers`.

10. **"glClientWaitSync timeout is strictly bounded"** (section 17b):
    Corrected: the end-to-end wait is not strictly bounded by the GL timeout
    due to intermediate waits in Zink. Documented the propagation path.

### 20.2 Claims that remain valid

- Mesa/Zink/RADV architecture is confirmed from source code.
- love-ps4 uses this architecture and reports OpenGL 4.6.
- Build procedure is documented and has been used by the port author.
- Memory allocation strategy is documented in ac_orbis_drm.c.
- OpenOrbis v0.5.4 works on 6.72 (this project's own tests).
- Piglet is GLES 2.0 only (this project's Stage C).

## 21. Remaining unknowns

1. Whether RADV's synchronization works on firmware 6.72.
2. Whether the two-EOP sequence is sufficient on 6.72.
3. Whether WB_ONION memory coherency behaves identically on 6.72.
4. Whether `sceGnmFlushGarlic()` is needed or sufficient on 6.72.
5. Maximum allocatable direct memory on 6.72.
6. Whether wsi_orbis opens VideoOut successfully on 6.72.
7. Whether the build succeeds on Debian/WSL.
8. Performance characteristics on 6.72 hardware.
9. Whether Kodi's 37 shaders compile on Mesa's GLSL compiler.
10. Whether Stage D's sync failure is caused by WC memory or by something else.

## 22. Final report

### 1. Historical commit information

- Branch: `freebuff/75ba26ef615539573c3c7a6d`
- Original document introduction: `341102f`.
- Previous major documentation revision: `147aad309a4acb259c305917c805be51d534a54d`.
- Audit revision 1: `9fa3144a91b47318bca3f6f72f2969148ee41176`.
- Audit revision 2: `0ef0ff1e892c517f4f76e29e69cd815f0540b761`.
- This document is the working copy; its commit is created by this update.
- Current HEAD is not recorded here; it changes with each commit.

### 2. Exact RADV synchronization implementation

- Submit: `ac_drm_cs_submit_raw2()` in `ac_orbis_drm.c` (~line 9317).
- Fence: EOP packet writes ticket to `orbis_fence_label` in WB_ONION memory.
- Poll: `ac_drm_cs_query_fence_status()` (~line 10644), signed comparison.
- Memory: WB_ONION (cached, coherent), `ORBIS_DIRECT_ALIGN` = 2 MiB.
- Flush: `sceGnmFlushGarlic()` + `__builtin_ia32_sfence()` before submit.
- EOP: two events (drain + write), `ORBIS_EV_CACHE_FLUSH_AND_INV_TS`.
- `sceGnmSubmitDone`: explicitly NOT called.
- Wait cap: 5 seconds (`ORBIS_WAIT_CAP_NS`).

### 3. Does RADV have a demonstrably different sync path from Stage D?

Yes. Three key differences:
1. Memory type: WB_ONION (coherent) vs Stage D's WC_GARLIC (write-combined).
2. EOP count: two (drain + write) vs Stage D's one.
3. Flush: `sceGnmFlushGarlic()` + sfence vs none in Stage D.

### 4. Is Stage D's failure likely relevant to Mesa?

Possibly, but not certainly. The memory-type difference (WC vs WB) plausibly
explains Stage D's specific failure (label not visible to CPU). RADV uses
coherent memory, so this failure mode is less likely. However, both use
`sceGnmSubmitCommandBuffers` and both depend on the GPU executing the EOP
packet. If the GPU hangs before the EOP, neither works. Firmware 6.72 behavior
is unverified for both. Cannot conclude RADV is immune.

### 5. VideoOut ownership findings

- wsi_orbis opens its own VideoOut handle internally, in wsi_orbis_scanout_create,
  when the swapchain is created.
- CPU diagnostics and Mesa presentation cannot share the same handle.
- CPU VideoOut can remain open through EGL init and window-surface creation.
- The handle must be released before the first eglSwapBuffers (swapchain creation).
- Whether two simultaneous handles are allowed on 6.72 is unverified.
- See section 18 for full design.

### 6. All material corrections to the document

- Commit hash clarification (section 16/22).
- System API availability relabeled as source-code evidence (sections 5.9, 9.2).
- Build reproducibility corrected for Freebuff VM (section 7).
- OpenGL 4.6 labeled as unverified on 6.72 (section 3.1).
- Memory limits labeled as 9.00-only (sections 10.2, 8).
- Success criteria corrected to distinguish command acceptance from GPU
  completion (section 19).
- Added sections 17-22 (RADV sync, VideoOut ownership, corrected criteria,
  audit, unknowns, final report).

### 7. Files changed

- `docs/15-mesa-ps4-feasibility-and-test-plan.md` (updated).

### 8. Build or validation performed

No build or packaging was performed. Documentation-only task.
No Stage E source was created.
