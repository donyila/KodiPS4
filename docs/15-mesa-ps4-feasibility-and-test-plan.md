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
  configurations.
- `ORBIS_VRAM_GARLIC=0` keeps everything in the arena (slower GPU).
- For a minimal diagnostic, 256-512 MiB arena should suffice.

### 5.9 Firmware-specific dependencies

- `ac_drm_query_firmware_version` returns 0 on gfx7 (Liverpool). All consumers
  are gated on GFX8 or later, so firmware version is inert on this generation.
- `sceKernelUsleep`, `sceKernelAllocateDirectMemory`, `sceKernelMapDirectMemory`,
  `sceKernelDebugOutText`, `sceGnmSubmitCommandBuffers`, `sceVideoOut*` are
  standard PS4 system calls available across firmware versions.
- No firmware-specific register sequences or init are needed for the Mesa path
  (unlike GNM direct, which needs firmware-captured init sequences).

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
| 19 | Triangle draw | glDrawArrays executes |
| 20 | Texture upload | glTexImage2D succeeds |
| 21 | Textured quad draw | glDrawArrays with texture succeeds |
| 22 | Frame present | eglSwapBuffers returns EGL_TRUE |
| 23 | Multi-frame present | N frames presented successfully |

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

- `341102f` (docs/15-mesa-ps4-feasibility-and-test-plan.md).

### Build and packaging validation

No build or packaging was performed. This is a documentation-only task.
No diagnostic application was created.
