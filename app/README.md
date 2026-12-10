# KodiPS4 - Native Test

A small native Orbis OS application and an installable PKG. It is the first
deliverable of Phase 1: a real PS4 program, not a Kodi build.

It draws with the CPU into `libSceVideoOut` display buffers, so it needs no
GNM, no shader compiler and no GPU renderer. It reads a DualShock 4 with
`libScePad`.

The directory also builds a second, smaller application, **Stage B**, which
shows one screen, needs no controller and exits by itself. Use it to separate a
package problem from an application problem.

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
make verify     # both PKGs: ELF, package tree, support modules, metadata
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

The build steps, in order:

1. `clang --target=x86_64-pc-freebsd12-elf` compiles the source.
2. `ld.lld -m elf_x86_64 -pie --script $OO_PS4_TOOLCHAIN/link.x` links the ELF
   against `crt1.o` and the SCE import stubs.
3. `create-fself` turns the ELF into `eboot.bin`.
4. `PkgTool.Core sfo_new` / `sfo_setentry` writes `sce_sys/param.sfo`.
5. `tools/make_icon0.py` draws a 512x512 `sce_sys/icon0.png`.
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

The two applications have different TITLE_IDs, so both can be installed at the
same time.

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

| Item | Main | Stage B |
|---|---|---|
| Toolchain | OpenOrbis v0.5.4, commit `0a1aaf9d` | same |
| Compiler | clang 18.1.8, ld.lld 18.1.8 | same |
| ELF | 142272 bytes | 124592 bytes |
| eboot.bin | 121600 bytes | 103760 bytes |
| PKG | 6619136 bytes | 6619136 bytes |
| PKG SHA-256 | `2a2066c0d33c23375940f37d8823ec7cc735a1b60f230f717d1ff775ba40f0ae` | `ba43ea51aa19d231f617a0afa9c4da526f6aafd0e13b54b7cf10cac7bcc678d9` |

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

This is a host build. Neither application has been run on a PS4. Nothing in
this repository proves that they start, draw or exit on Orbis OS.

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

If an application still fails, keep the console on and read the kernel log.
`printf` output goes to the kernel log. Use GoldHEN's log viewer (or FTP to
`/dev/klog`), and report the `stage-b:` or application lines and the last line
before the failure.

## Layout

```
app/
  Makefile              build, package, verify (main and Stage B)
  src/main.c            main application
  src/stage_b.c         Stage B diagnostic application
  src/font8x8.h         8x8 bitmap font (public domain, see header)
  tools/make_icon0.py   icon0.png generator
  tools/check_pkg.py    PKG structure, support module and metadata check
```

## License

The application is part of KodiPS4 and is licensed GPL-2.0-or-later, like the
rest of the repository. The font table is public domain. The OpenOrbis tools
and support modules are build inputs and are not part of this source tree.
