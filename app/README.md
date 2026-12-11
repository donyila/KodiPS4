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
| APP_TYPE | 1 (application) |
| ATTRIBUTE | 0 |
| CATEGORY | gde |
| FORMAT | not set |
| SYSTEM_VER | 0 |
| SYSTEM_VER | 0 |

Stage C differs from the main and Stage B packages in **one** field only:
`CATEGORY gde` instead of `gd`. That is the first controlled metadata
experiment (see "Controlled metadata test" below). An earlier build changed
five fields at once and started to a black screen (see "The black screen, and
why the metadata went back").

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

Run on the console with the checkpoint build, the CPU diagnostic screen was
visible and checkpoints 1 to 9 were `OK`. Checkpoint 10 (`EGL display`) was
`FAIL 0x00003000`.

`0x3000` is `EGL_SUCCESS`, not an error. So the value is not the cause of the
failure: the call returned no display and set no EGL error. The EGL
specification allows this, because `eglGetDisplay` reports "no display" by its
return value and not by an error code. The real failure is inside Piglet
library start, before EGL reports anything.

The code prints the four values apart so they cannot be confused:

| # | Value | Type |
|---|---|---|
| 1 | native display argument, `EGL_DEFAULT_DISPLAY` | `int`, `0` |
| 2 | return value of `eglGetDisplay` | `EGLDisplay`, an address |
| 3 | `EGL_NO_DISPLAY` | `EGLDisplay`, `0` |
| 4 | `eglGetError()` read at once after the call | `EGLint`, `0x3000` = `EGL_SUCCESS` |

The error is read before any other EGL call, so nothing can consume it first.
The same four values are also drawn on the checkpoint screen under the list.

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

### The black screen, and why the metadata went back

The build after that (SHA-256 `a6a68234…`, commit `e96f244`) started to a
**black screen**: no text, no report, no response. The build before it showed
the CPU report screen. So the change of the package identity caused it, and
those launch values are not valid for this console (firmware 6.72, GoldHEN).

What the toolchain itself does, read in
`$OO_PS4_TOOLCHAIN/samples/piglet/Makefile`:

| Field | OpenOrbis Piglet sample |
|---|---|
| APP_TYPE | 1 |
| ATTRIBUTE | 0 (declared `maxsize 18`) |
| CATEGORY | gde |
| FORMAT | obs |
| SYSTEM_VER | 1020 |
| PAID | `0x3800000000000035` with `--authinfo` |

The sample keeps `APP_TYPE 1`. The black-screen build used `APP_TYPE 0`,
`ATTRIBUTE 0x20814016` and `ATTRIBUTE2 6`, and the sample uses none of them.
`ATTRIBUTE 0x20814016` sets many flag bits at once; a flag bit can change how
the shell starts and shows the app. A black screen with no output at all fits
a launch and display path that differs from a normal application.

Stage C now uses only values that are proven on this console: `APP_TYPE 1`,
`ATTRIBUTE 0`, `CATEGORY gd`, `SYSTEM_VER 0`—the same as the main app, which
installs, starts and draws. A GPU test that cannot be seen proves nothing.

Two sample values remain candidates for a later, controlled test:
`CATEGORY gde` with `FORMAT obs` (both are one change, because `FORMAT` is
only meaningful with `gde`), and the sample PAID `0x3800000000000035` with
`--authinfo`. Test them one step at a time and keep the CPU screen visible.

### Stage C checkpoints

Stage C no longer waits until the end to show what happened. It opens VideoOut
first, then draws a checkpoint screen and presents it. After every step it
redraws the screen and presents it again, so the TV always shows the last step
and its result:

| # | Checkpoint |
|---|---|
| 1 | Application entry (main) |
| 2 | VideoOut open |
| 3 | VideoOut flip queue |
| 4 | CPU framebuffer memory |
| 5 | CPU framebuffer register |
| 6 | CPU screen presented |
| 7 | Controller open |
| 8 | Piglet module load |
| 9 | Piglet configuration |
| 10 | EGL display |
| 11 | eglInitialize |
| 12 | eglBindAPI |
| 13 | eglChooseConfig |
| 14 | eglCreateWindowSurface |
| 15 | eglCreateContext |
| 16 | eglMakeCurrent |
| 17 | GPU scene |

Each line shows `OK`, `FAIL`, or `....` (running) and the return code or error
code. The line "Last line:" repeats the newest result in plain text. A step
that fails keeps the screen visible; a step that hangs leaves its `....` line
on the TV, which names the exact call that blocked.

Every checkpoint also goes to stdout and to `/dev/klog`, with the prefix
`stage-gpu:`. Read them with GoldHEN or FTP to `/dev/klog`.

EGL now prints more data: the size of `EGLNativeDisplayType`, `EGLDisplay` and
`EGLint`, the native display argument, the returned handle, `EGL_NO_DISPLAY`,
`eglGetError()` with its name, and the error state before the call. Each value
is on its own line, with the prefix `[1]` to `[4]`, and the same four lines are
drawn on the checkpoint screen.
The step code stores the EGL error instead of our own `1`.

### Step 1: Piglet memory diagnostics and candidate list (v0.4.0)

Source of all values: the Ship of Harkinian PS4 port, `Ps4Platform.cpp`
(branch `ps4`), functions `LogMemory()` and `InitGraphics()` and the table
`kPigletCandidates`. Nothing else changed: the package metadata, the PAID
value, the CPU framebuffer, the EGL calls and the checkpoints are as before.

Memory is logged three times, in MiB: total direct memory, the largest free
direct block and the free flexible memory. The two functions in
`orbis/libkernel.h` declare their out parameters by value
(`int32_t sceKernelAvailableDirectMemorySize(off_t, off_t, size_t, off_t, size_t)`),
so the code casts them to the real signatures, as the reference does.

Six memory configurations are tried in order, and `eglGetDisplay` decides each
one. A candidate is skipped when the reference says it needs a free direct
block larger than the one we have.

| # | System | Video | Flexible | Draw cmd | Lcue | Needs free direct |
|---|---|---|---|---|---|---|
| 1 | 128 MiB | 512 MiB | 236 MiB | 4 MiB | 4 MiB | 700 MiB |
| 2 | 128 MiB | 512 MiB | 208 MiB | 4 MiB | 4 MiB | 700 MiB |
| 3 | 128 MiB | 512 MiB | 208 MiB | 1 MiB | 1 MiB | 700 MiB |
| 4 | 64 MiB | 128 MiB | 208 MiB | 1 MiB | 1 MiB | none |
| 5 | 64 MiB | 128 MiB | 176 MiB | 1 MiB | 1 MiB | none |
| 6 | 64 MiB | 128 MiB | 64 MiB | 1 MiB | 1 MiB | none |

`flags`, `processOrder`, `dbgPosCmd_0x40`, `dbgPosCmd_0x44` and `unk_0x5C`
keep the reference values. The screen shows one line per candidate with its
values, the result, the EGL error and the free direct block.

Result on the console: **not tested yet**. Nothing in this build is known to
run on hardware. The next step is to install it and read the memory lines and
the candidate lines.

### Controlled metadata test (next steps, one change at a time)

The order below keeps a working, visible application at every step. Build a
PKG, run it on the console, and keep the result only if the CPU checkpoint
screen appears and reaches `EGL display` with a real value:

0. Control (commit `8afedc3`): `APP_TYPE 1`, `ATTRIBUTE 0`, `CATEGORY gd`,
   `SYSTEM_VER 0`. Result on the console: screen up, checkpoints 1 to 9 `OK`,
   `EGL display` `FAIL 0x00003000` (no display, no EGL error).
1. **This build, one change:** `CATEGORY gde`. Everything else is the control:
   `APP_TYPE 1`, `ATTRIBUTE 0`, `SYSTEM_VER 0`, no `ATTRIBUTE2`, no `FORMAT`,
   same TITLE_ID, CONTENT_ID and PAID.
   Expected: the same screen sequence. Record whether `EGL display` passes,
   and the four EGL values.
2. Only if step 1 keeps the screen and `EGL display` still fails: add `FORMAT
obs`, still with `CATEGORY gde`. Nothing else.
3. Only if step 2 keeps the screen and still fails: change only the PAID to the
   sample value `0x3800000000000035` (with the sample `--authinfo`).
4. Never change `APP_TYPE`, `ATTRIBUTE`, `ATTRIBUTE2` or `SYSTEM_VER` without
a separate test, because the black screen came from that group.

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

Built on the Freebuff Linux VM on 2026-12-11 (Stage C `CATEGORY gde`, version
0.3.0):

| Item | Main | Stage B | Stage C (GPU) |
|---|---|---|---|
| Toolchain | OpenOrbis v0.5.4, commit `0a1aaf9d` | same | same |
| Compiler | clang 18.1.8, ld.lld 18.1.8 | same | same |
| ELF | 142272 bytes | 124592 bytes | 127440 bytes |
| eboot.bin | 121600 bytes | 103760 bytes | 107168 bytes |
| PKG | 6619136 bytes | 6619136 bytes | 6619136 bytes |
| PKG SHA-256 | `e16a308bce2c218f1778b98a8711e2576d4b7401bec437b46a87227454a072e8` | `d73564ad258bbdfc9a64d0fadfdfbecf07fe29c9c274f012f79a73f435d3f409` | `85bbd834ef47d3b44aa94717d7f10d1cc7189cfd7ec70d0f78855aba0b0b9ba6` |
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
- Stage C was run on the same console four times.
  1. First build (`gd`): started, loaded the Piglet module (`0x00000083`),
     `scePigletSetConfigurationVSH` succeeded, `eglGetDisplay` returned no
     display, report screen shown.
  2. Second build, with five changed launch values: black screen.
  3. Checkpoint build (`c1a98f10…`, `gd`): the CPU screen was visible and
     checkpoints 1 to 9 were `OK` (application entry, VideoOut open, flip
     queue, framebuffer memory, framebuffer register, CPU screen presented,
     controller open, Piglet module load `0x0000008B`, Piglet configuration
     `0x00000001`). Checkpoint 10 (`EGL display`) was `FAIL 0x00003000`, that
     is `EGL_SUCCESS`: no display, no EGL error.
  4. This build (`gde`, SHA-256 `85bbd834…`) has **not** been run on a PS4 yet.
     GPU rendering is still unproven.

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
3. Expected screen sequence:
   - A dark screen with the title "KodiPS4 GPU Test  Stage C checkpoints"
     appears at once. Lines 1 to 6 (application entry, VideoOut open, flip
     queue, framebuffer memory, framebuffer register, CPU screen presented)
     show `OK`.
   - Line 7 (controller) shows `OK` or `FAIL`.
   - Line 8 (Piglet module load) shows `OK`.
   - Line 9 (Piglet configuration) shows `OK`.
   - Line 10 (EGL display) shows `OK` or `FAIL` with a code, and the four
     `[1]` to `[4]` lines under the list show the argument, the returned
     handle, `EGL_NO_DISPLAY` and the error. With the `gd` control build it
     showed `FAIL 0x00003000`; this build uses `gde`.
   - If line 10 fails, the screen stays on the TV for 90 seconds with all
     lines and the "Last line:" text. Press CROSS to exit.
   - If line 10 passes, lines 11 to 16 run, then the GPU scene draws for 45
     seconds, then the report screen shows the frames, FPS and GL strings.
   - If a line shows `....` and does not change, that call is blocked. Note
     the line number and the "Last line:" text.
4. On success the GPU scene shows eight colour bars, four coloured rectangles,
   an orange square that moves left and right, a green progress bar and white
text with the GL version, renderer name, frame number and FPS. The scene ends
after 45 seconds, or when you press CIRCLE or OPTIONS.
5. After the scene, the report screen shows every step with OK or FAIL and an
error code, the number of frames, the average FPS, and the GL strings.
   Press CROSS to return to the home screen.
6. If a step fails, report the failing line and its code, plus the
   `stage-gpu:` lines from the kernel log (`/dev/klog`).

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
