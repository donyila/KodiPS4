# KodiPS4 - Native Test

A small native Orbis OS application and an installable PKG. It is the first
deliverable of Phase 1: a real PS4 program, not a Kodi build.

It draws with the CPU into `libSceVideoOut` display buffers, so it needs no
GNM, no shader compiler and no GPU renderer. It reads a DualShock 4 with
`libScePad`.

The directory also builds two test applications:

- **Stage B**: one screen, no controller, exits by itself. It tells a package
  problem apart from an application problem.
- **Stage C (GPU)**: draws a test scene on the GPU with OpenGL ES 2.0 through
  `libScePigletv2VSH`, presents it with vsync, and then shows a CPU report of
  every step. It has its own TITLE_ID, so it does not touch the main build.

All three use the official Kodi icon (`icon.png` at the repository root) as
`sce_sys/icon0.png`.

## What it shows

Main application (`KodiPS4 Native Test`):

- Title screen: "KodiPS4 - Native Test", version and a main menu.
- Runtime status: display resolution, framebuffer size, frame counter, FPS,
  uptime, controller state, renderer name.
- "Show colour bars": eight full-height CPU-drawn bars.
- "Controller input test": buttons, raw button bits and the left stick.
- "About this build": version, build date, title ID, toolchain, graphics path.
- "Exit to PS4 menu": closes the pad and video handles, frees direct memory,
  and calls `sceSystemServiceLoadExec("exit", NULL)`.

Controls: UP/DOWN move, CROSS select, CIRCLE back.

Stage B diagnostic (`KodiPS4 Stage B Test`):

- Opens `libSceVideoOut`, takes direct memory, registers two 1920x1080 buffers.
- Draws a test screen with the Frame number and the uptime.
- Runs for 20 seconds, releases everything and returns to the home screen.
- Uses no controller, no user service, no GNM and no shader.

Stage C GPU test (`KodiPS4 GPU Test`):

- Loads `libScePigletv2VSH.sprx` and creates an EGL display, surface and
  OpenGL ES 2.0 context at 1920x1080.
- Draws a GPU scene: background, a header, eight colour bars, four coloured
  rectangles, a moving square, a progress bar and readable text.
- Presents with a vsynced swap, logs the frame rate, and stops after 45
  seconds or when CIRCLE is pressed.
- Frees the context, unloads the module, and then draws a CPU report screen
  with the result of every step and its error code.
- The drawing uses `glClear` with `glScissor`: solid rectangles, and text made
  of one clear per run of glyph pixels. That needs no shader program (see the
  GPU section below).

## Requirements

- OpenOrbis PS4 Toolchain **v0.5.4** (`toolchain-llvm-18.tar.gz` from the
  OpenOrbis release page). It supplies `link.x`, `crt1.o`, the import stubs,
  `create-fself`, `create-gp4`, `PkgTool.Core` and the support modules that the
  PKG needs (see below).
- Clang and lld **18.1.8**. `PkgTool.Core` is a .NET binary: the host needs ICU
  or `DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1` (the Makefile sets it), and
  .NET 6 needs `libssl.so.1.1` on modern distributions.
- Python 3 for the icon and the PKG check.
- No Sony binary is used or shipped. The PKG contains our `eboot.bin`, our
  `param.sfo`, our icon, the keystone that PkgTool generates, and three support
  files that come from the OpenOrbis release samples.

## Build

```sh
export OO_PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain

cd app
make            # main application: ELF, eboot.bin, pkg.gp4, PKG
make diag       # Stage B diagnostic: ELF, eboot.bin, pkg.gp4, PKG
make gpu        # Stage C GPU test: ELF, eboot.bin, pkg.gp4, PKG
make verify     # all three PKGs: ELF, package tree, support modules, metadata, icon
```

Outputs, all in `app/build/` (not in Git):

| File | Content |
|---|---|
| `kodi-ps4-native.elf` | Orbis ELF, the link output |
| `eboot.bin` | SELF boot image placed in the PKG |
| `IV0000-KODI00001_00-KODIPS4NATIVE000.pkg` | Main application PKG |
| `stage-b/kodi-ps4-stage-b.elf` | Stage B ELF |
| `stage-b/eboot.bin` | Stage B SELF image |
| `stage-b/IV0000-KODI00002_00-KODIDIAG00000001.pkg` | Stage B PKG |
| `gpu/kodi-ps4-gpu-test.elf` | Stage C ELF |
| `gpu/eboot.bin` | Stage C SELF image |
| `gpu/IV0000-KODI00003_00-KODIGPUTEST00001.pkg` | Stage C PKG |

The build steps, in order:

1. `clang --target=x86_64-pc-freebsd12-elf` compiles the source.
2. `ld.lld -m elf_x86_64 -pie --script $OO_PS4_TOOLCHAIN/link.x` links the ELF
   against `crt1.o` and the SCE import stubs.
3. `create-fself` turns the ELF into `eboot.bin`.
4. `PkgTool.Core sfo_new` / `sfo_setentry` writes `sce_sys/param.sfo`.
5. `tools/make_icon0.py` reads the official `icon.png` from the repository root
   and writes a 512x512 RGBA `sce_sys/icon0.png`. The source file is not
   changed.
6. Three support files are copied from `$OO_PS4_TOOLCHAIN/samples/hello_world`:
   `sce_module/libc.prx`, `sce_module/libSceFios2.prx` and
   `sce_sys/about/right.sprx`.
7. `create-gp4` writes `pkg.gp4` with all six files; `PkgTool.Core pkg_build`
   writes the PKG.

## Package metadata

Main application:

| Field | Value |
|---|---|
| TITLE | KodiPS4 Native Test |
| TITLE_ID | KODI00001 |
| CONTENT_ID | IV0000-KODI00001_00-KODIPS4NATIVE000 |
| VERSION | 01.00 |
| APP_TYPE | 1 (application) |
| CATEGORY | gd |
| SYSTEM_VER | 0 |

Stage B diagnostic:

| Field | Value |
|---|---|
| TITLE | KodiPS4 Stage B Test |
| TITLE_ID | KODI00002 |
| CONTENT_ID | IV0000-KODI00002_00-KODIDIAG00000001 |
| VERSION | 01.00 |
| APP_TYPE | 1 (application) |
| CATEGORY | gd |
| SYSTEM_VER | 0 |

Stage C GPU test:

| Field | Value |
|---|---|
| TITLE | KodiPS4 GPU Test |
| TITLE_ID | KODI00003 |
| CONTENT_ID | IV0000-KODI00003_00-KODIGPUTEST00001 |
| VERSION | 01.00 |
| APP_TYPE | 0 |
| CATEGORY | gde (Non-Game Mini App / Video Service Native App) |
| FORMAT | obs |
| ATTRIBUTE | 0x20814016 |
| ATTRIBUTE2 | 0x6 |
| SYSTEM_VER | 0x3fc |

Stage C uses different launch values from the other two applications on
purpose: the shell must start it as an app that may use Piglet (see "Why
`eglGetDisplay` returned no display" below).

The three applications have different TITLE_IDs, so all of them can be
installed at the same time.

## GPU rendering: what the toolchain gives us, and what it does not

The OpenOrbis toolchain v0.5.4 provides two ways to reach the GPU:

1. **`libSceGnmDriver`**: the stub library and `orbis/GnmDriver.h` exist, and
   the header declares real functions (`sceGnmDrawInitDefaultHardwareState350`,
   `sceGnmSetVsShader`, `sceGnmSubmitAndFlipCommandBuffers`, ...). But
   `orbis/_types/gnm.h` contains only one small type, there is no GNM sample in
   `samples/`, and there is no PSSL/PSBC shader compiler and no precompiled
   shader binary anywhere in the release. A GNM draw needs a shader binary and
   a render target setup that the toolchain does not provide, so a correct GNM
   program cannot be built from the toolchain alone.
2. **`libScePigletv2VSH`**: OpenGL ES 2.0 and EGL 1.4 as a system library, with
   headers (`orbis/Pigletv2VSH.h`, `EGL/`, `GLES2/`), an import stub and a full
   sample in `samples/piglet`. This path needs no shader compiler at build
   time, but on the PS4 the only way to give the driver a shader is
   `glShaderBinary` (PSSL format), and the system shader table symbol cannot be
   used from a plain C build. So Stage C does not use a shader program at all.

Stage C therefore tests the GPU with the calls that need no shader:
`glViewport`, `glScissor`, `glClearColor`, `glClear` and `eglSwapBuffers`.
Those calls still go through the GPU driver, the GPU command stream and the
GPU render target, so a correct picture proves that the GPU is initialized,
that commands are submitted and that presentation with vsync works.

The exact missing component for a full shader-based renderer is a **PS4
shader binary compiler** (PSBC/PSSL) or a set of ready shader binaries. The
smallest next step is to add one: compile two small shaders offline, commit
the resulting `.sb` files, and load them with `glShaderBinary` in the same
Stage C program, or build a GNM renderer with the same shaders.

### Why `eglGetDisplay` returned no display

The Stage C code path is correct, but the first console run stopped at
`eglGetDisplay` with `FAIL 0x00000001`. That number was our own marker for
"the call returned `EGL_NO_DISPLAY`", not an EGL error code. The call really
did return no display.

What the headers and the sample show:

- `EGL/eglplatform.h` defines `EGLNativeDisplayType` as `int` when `__PIGLET__`
  is set, so `EGL_DEFAULT_DISPLAY` is the integer `0`, and `EGLDisplay` is a
  pointer.
- `EGL_NO_DISPLAY` is `(EGLDisplay)0`. A `NULL` return means "no display" and
generates no EGL error; the EGL specification says so for
  `eglGetDisplay`.
- Our order matches `samples/piglet/piglet/PigletApplication.cpp`: load the
  Piglet module, call `scePigletSetConfigurationVSH`, then `eglGetDisplay`.
  The module load and the configuration call both succeed.

Why the compositor returns nothing: Piglet does not allocate its
`systemSharedMemorySize` and `videoSharedMemorySize` itself. It asks the
`GnmCompositor` process over IPC for direct memory, and that process sets the
budget from the **launch parameters of the application**. A homebrew package
with `APP_TYPE 1` and `CATEGORY gd` (a "game") gets a game budget and no
video memory for Piglet. flatz documented this exact failure in his OpenGL ES
write-up: `[PIG]C-pglInitializeLibrary:229 - Failed to initialize platform
layer!`, then `[PIG]E-eglGetDisplay:684 - Out of memory!`, and `eglGetDisplay`
returning `NULL`; his fix was to launch the app under a non-game category.

Hardware-verified projects use the RetroArch for PS4 launch values for any
app that draws with Piglet, with the same OpenOrbis `create-fself` and default
PAID (`0x3800000000000011`): `APP_TYPE 0`, `CATEGORY gde`, `FORMAT obs`,
`ATTRIBUTE 0x20814016`, `ATTRIBUTE2 0x6`, `SYSTEM_VER 0x3fc`. Their notes say
the plain OpenOrbis sample values make Piglet return no EGL display.

So the fix is in the package metadata, not in the EGL code:

- Stage C now writes those launch values into `sce_sys/param.sfo`.
- The main and Stage B packages keep their working values (`APP_TYPE 1`,
  `CATEGORY gd`), because they do not use Piglet. Their code is unchanged.
- `tools/check_pkg.py` takes the expected category as a third argument, so
  `make verify` checks `gde` for Stage C and `gd` for the other two.

The EGL step now also prints more data before the report screen: the size of
`EGLNativeDisplayType` and `EGLDisplay`, the value of `EGL_DEFAULT_DISPLAY`,
the returned handle, and `eglGetError()`. The step code stores the EGL error
instead of our own `1`. If the call fails again, the log names the cause and
points at `/dev/klog` (`[PIG] ... Out of memory`).

### Why the ID changed (CE-32957-6)

The first PKG used TITLE_ID `KODIP0001` and failed to install with
`CE-32957-6` (`SCE_BGFT_ERROR_INVALID_CONTENTID`). The console checks each
character of these strings:

- TITLE_ID must be `[A-Z]{4}[0-9]{5}`: four letters, then five digits.
  `KODIP0001` has a letter (`P`) where a digit must be.
- CONTENT_ID must be `[A-Z]{2}[0-9]{4}-[A-Z]{4}[0-9]{5}_[0-9]{2}-[A-Z0-9]{16}`,
  and characters 7..15 must equal the TITLE_ID.

The content ID inherits the bad TITLE_ID, so both were rejected. `KODI00001`
follows the rule (`KODI` + `00001`) and keeps the same name and title.

### Why the application did not start (launch failure)

The PKG with SHA-256 `86224d6daf4942763a2a7f538af4678e7c12f14986ff22a2cd7ffb9a49340352`
installed, then the console showed "Cannot continue using the application. The
data for the following application is corrupted." No numeric code appeared.

The cause was the package content, not the executable. That PKG held only four
files in its inner PFS: `eboot.bin`, `sce_sys/param.sfo`, `sce_sys/icon0.png`
and the generated `sce_sys/keystone`. Three files were missing:

| File | What it is |
|---|---|
| `sce_module/libc.prx` | OpenOrbis libc module that the loader needs at start |
| `sce_module/libSceFios2.prx` | OpenOrbis file I/O module that libc uses |
| `sce_sys/about/right.sprx` | Rights file that the package layout expects |

The OpenOrbis sample Makefiles always pass these three files to `create-gp4`
(`$(LIBMODULES)` and `sce_sys/about/right.sprx`); our Makefile did not. Without
them the console treats the installed application data as incomplete and
refuses to start it.

Evidence:

- The OpenOrbis `samples/hello_world/Makefile` packages `sce_sys/about/right.sprx`
  and every file in `sce_module/`.
- The toolchain release ships the three files; their SHA-256 values match the
  published reference values exactly (`39ad5367…`, `3f8236c5…`, `e3416f9c…`).
- A separately published, console-verified PKG for the same toolchain lists
  `eboot.bin`, `sce_module/libc.prx`, `sce_module/libSceFios2.prx`,
  `sce_sys/about/right.sprx` and `sce_sys/keystone` in its inner PFS, and names
  the missing modules as the cause of this exact message.
- The ELF itself is a valid Orbis executable: ELF64 x86-64 PIE, entry at
  `0x97a0`, four LOAD segments, `libkernel.so` plus one import stub per SCE
  library, no libc dynamic import. `eboot.bin` starts with SELF magic
  `4F 15 3D 1D`. `pkg_validate` reports every hash and signature as OK.

`make verify` now fails if any of the three files is missing, so this defect
cannot pass unnoticed again. The checker was run against the PKG that failed on
the console and exits 1 with
`sce_module/libc.prx is missing from the PKG: the console wants it at launch`.

The application code itself was not proven faulty. The startup path was still
reviewed: `sceVideoOutOpen` (`ORBIS_VIDEO_USER_MAIN` = `0xFF`,
`ORBIS_VIDEO_OUT_BUS_MAIN` = `0`), the flip event queue, direct memory
allocation and mapping, `sceVideoOutSetBufferAttribute` (A8B8G8R8, linear
tiling), buffer registration, `scePadInit` and `scePadOpen`. All imports are
public Orbis libraries that firmware 6.72 provides.

## Build result

Built on the Freebuff Linux VM on 2026-12-10:

| Item | Main | Stage B | Stage C (GPU) |
|---|---|---|---|
| Toolchain | OpenOrbis v0.5.4, commit `0a1aaf9d` | same | same |
| Compiler | clang 18.1.8, ld.lld 18.1.8 | same | same |
| ELF | 142272 bytes | 124592 bytes | 127008 bytes |
| eboot.bin | 121600 bytes | 103760 bytes | 106752 bytes |
| PKG | 6619136 bytes | 6619136 bytes | 6619136 bytes |
| PKG SHA-256 | `158e2045a349476566ea4bac09b8ceb7fd112fc5840ef9e0eb754f050a4ca11c` | `8615dd5c2e1cfc830014ec770b5b050ee1f11ae066d1a595a55936e31ce4caa5` | `a6a682341600d32df606ad6f30ea05947a5077e9d4e024d2f4b3667142314179` |
| icon0.png | 512x512, from `icon.png` | same | same |

A rebuild does not produce the same PKG bytes: `create-gp4` writes a build
timestamp into `pkg.gp4`, and `eboot.bin` contains the compile date. Both PKGs
have the same size because PkgTool pads the image; the file list and the
checksum identify a build, not the size.

Verified on the host (`make verify` exit 0, `pkg_validate` all `[OK]`):

- PKG magic and type, size a multiple of 64 KiB.
- Inner PFS contains `eboot.bin` (SELF magic checked), `sce_sys/keystone`,
  `sce_module/libc.prx`, `sce_module/libSceFios2.prx`,
  `sce_sys/about/right.sprx`.
- `param.sfo` and `icon0.png` in the PKG entry table, with the fields above.
- Header CONTENT_ID, `param.sfo` CONTENT_ID and the file name agree and follow
  the console rules.

- `icon0.png` in all three PKGs is 512x512 and is byte-identical to the file
  made from the official `icon.png`.

Console status:

- The main application was tested on a PS4 Slim CUH-2116A, firmware 6.72,
  GoldHEN 2.4b16.5: it installs, starts, draws, reads the controller, draws the
  colour bars and exits to the home screen. Stage B was not retested after that
  result.
- Stage C was run on the same console: the app started, the Piglet module
  loaded (`0x00000083`) and `scePigletSetConfigurationVSH` succeeded, then
  `eglGetDisplay` returned no display and the CPU report screen showed
  `GPU RENDER PATH: FAIL`. The package launch values were changed as
  described above. The new PKG has **not** been run on a PS4 yet, so GPU
  rendering is still unproven.

## Install on the console (manual step)

Target: PS4 Slim CUH-2116A, firmware 6.72, GoldHEN 2.4b16.5.

If the old build is still installed, delete it from the home screen first
(OPTIONS → Delete). Old and new builds share their TITLE_IDs.

1. Copy both PKGs to the root of a USB drive formatted as exFAT or FAT32:
   `IV0000-KODI00002_00-KODIDIAG00000001.pkg` (Stage B) and
   `IV0000-KODI00001_00-KODIPS4NATIVE000.pkg` (main application).
2. Plug the drive into the PS4 and start GoldHEN.
3. Open **Settings → GoldHEN → Package Installer**, select the **Stage B** PKG,
   install it, then start **KodiPS4 Stage B Test**.
4. Stage B must show "VIDEO OUTPUT IS WORKING" with a frame counter, then
   return to the home screen after 20 seconds. If it does, the package and
   `libSceVideoOut` are correct.
5. Install the main PKG and start **KodiPS4 Native Test**. Expected: the menu
   with title, version and status, controller navigation, CIRCLE back, and
   "Exit to PS4 menu".

Stage C GPU test:

1. Copy `IV0000-KODI00003_00-KODIGPUTEST00001.pkg` to the USB drive (same
   drive as above) and install it with **Settings → GoldHEN → Package
   Installer**.
2. Start **KodiPS4 GPU Test** and wait a few seconds.
3. Expected on success: a dark screen with eight colour bars, four coloured
   rectangles, an orange square that moves left and right, a green progress
   bar and white text with the GL version, renderer name, frame number and
   FPS. The scene ends after 45 seconds, or when you press CIRCLE or OPTIONS.
4. After the scene, a report screen shows every step with OK or FAIL and an
   error code, the number of frames, the average FPS, and the GL strings.
   Press CROSS to return to the home screen.
5. If the GPU step fails, the report screen shows the failing call and its
   error code. Report those lines, plus the `stage-gpu:` lines from the kernel
   log (`/dev/klog`).

If an application still fails, keep the console on and read the kernel log.
`printf` output goes to the kernel log. Use GoldHEN's log viewer (or FTP to
`/dev/klog`), and report the `stage-b:` or application lines and the last line
before the failure.

## Layout

```
app/
  Makefile              build, package, verify (main and Stage B)
  src/main.c            main application (CPU renderer)
  src/stage_b.c         Stage B diagnostic application
  src/stage_gpu.c       Stage C GPU test (OpenGL ES 2.0 through Piglet)
  src/font8x8.h         8x8 bitmap font (public domain, see header)
  tools/make_icon0.py   makes sce_sys/icon0.png from the official icon.png
  tools/check_pkg.py    PKG structure, support module and metadata check
```

## License

The application is part of KodiPS4 and is licensed GPL-2.0-or-later, like the
rest of the repository. The font table is public domain. The OpenOrbis tools
and support modules are build inputs and are not part of this source tree.
