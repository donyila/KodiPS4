# KodiPS4 - Native Test

A small native Orbis OS application and an installable PKG. It is the first
deliverable of Phase 1: a real PS4 program, not a Kodi build.

It draws with the CPU into `libSceVideoOut` display buffers, so it needs no
GNM, no shader compiler and no GPU renderer. It reads a DualShock 4 with
`libScePad`.

## What it shows

- Title screen: "KodiPS4 - Native Test", version and a main menu.
- Runtime status: display resolution, framebuffer size, frame counter, FPS,
  uptime, controller state, renderer name.
- "Show colour bars": eight full-height CPU-drawn bars.
- "Controller input test": buttons, raw button bits and the left stick.
- "About this build": version, build date, title ID, toolchain, graphics path.
- "Exit to PS4 menu": closes the pad and video handles, frees direct memory,
  and calls `sceSystemServiceLoadExec("exit", NULL)`.

Controls: UP/DOWN move, CROSS select, CIRCLE back.

## Requirements

- OpenOrbis PS4 Toolchain **v0.5.4** (`toolchain-llvm-18.tar.gz` from the
  OpenOrbis release page). It supplies `link.x`, `crt1.o`, the import stubs,
  `create-fself`, `create-gp4` and `PkgTool.Core`.
- Clang and lld **18.1.8**. `PkgTool.Core` is a .NET binary: the host needs ICU
  or `DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1` (the Makefile sets it), and
  .NET 6 needs `libssl.so.1.1` on modern distributions.
- Python 3 for the icon and the PKG check.
- No Sony binary is used or shipped. The PKG contains only our `eboot.bin`,
  our `param.sfo`, our icon and the keystone that PkgTool generates.

## Build

```sh
export OO_PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain
export OO_PS4_TOOLCHAIN_VERSION=v0.5.4

cd app
make            # ELF, eboot.bin, pkg.gp4, PKG
make verify     # ELF segments, PKG tree, param.sfo fields, icon
```

Outputs, all in `app/build/` (not in Git):

| File | Content |
|---|---|
| `kodi-ps4-native.elf` | Orbis ELF, the link output |
| `kodi-ps4-native.oelf` | ELF after `create-fself` |
| `eboot.bin` | Encrypted boot image placed in the PKG |
| `pkg.gp4` | Package project file |
| `IV0000-KODI00001_00-KODIPS4NATIVE000.pkg` | Installable fake PKG |

The build steps, in order:

1. `clang --target=x86_64-pc-freebsd12-elf` compiles `src/main.c`.
2. `ld.lld -m elf_x86_64 -pie --script $OO_PS4_TOOLCHAIN/link.x` links the ELF
   against `crt1.o`, `libc`, `libkernel`, `libSceVideoOut`, `libScePad`,
   `libSceUserService`, `libSceSystemService`.
3. `create-fself` turns the ELF into `eboot.bin`.
4. `PkgTool.Core sfo_new` / `sfo_setentry` writes `sce_sys/param.sfo`.
5. `tools/make_icon0.py` draws a 512x512 `sce_sys/icon0.png`.
6. `create-gp4` writes `pkg.gp4`; `PkgTool.Core pkg_build` writes the PKG.

## Package metadata

| Field | Value |
|---|---|
| TITLE | KodiPS4 Native Test |
| TITLE_ID | KODI00001 |
| CONTENT_ID | IV0000-KODI00001_00-KODIPS4NATIVE000 |
| VERSION | 01.00 |
| APP_TYPE | 1 (application) |
| CATEGORY | gd |
| SYSTEM_VER | 0 |

### Why the ID changed (CE-32957-6)

The first PKG used TITLE_ID `KODIP0001` and failed to install with
`CE-32957-6` (`SCE_BGFT_ERROR_INVALID_CONTENTID`). The console checks
each character of these strings:

- TITLE_ID must be `[A-Z]{4}[0-9]{5}`: four letters, then five digits.
  `KODIP0001` has a letter (`P`) where a digit must be.
- CONTENT_ID must be `[A-Z]{2}[0-9]{4}-[A-Z]{4}[0-9]{5}_[0-9]{2}-[A-Z0-9]{16}`,
  and characters 7..15 must equal the TITLE_ID.

The content ID inherits the bad TITLE_ID, so both were rejected. `KODI00001`
follows the rule (`KODI` + `00001`) and keeps the same name and title.
`make verify` now checks the header content ID, the `param.sfo` values, their
agreement and these patterns, so this defect cannot pass unnoticed again.

## Build result

Built on the Freebuff Linux VM on 2026-12-10:

| Item | Value |
|---|---|
| Toolchain | OpenOrbis PS4 Toolchain v0.5.4, commit `0a1aaf9dd4a92695538bdeb09fb056d06dd11725` |
| Compiler | clang 18.1.8, ld.lld 18.1.8 |
| ELF | `kodi-ps4-native.elf`, 142088 bytes |
| eboot.bin | 121520 bytes |
| PKG | 6619136 bytes (6.31 MiB) |
| PKG SHA-256 | `86224d6daf4942763a2a7f538af4678e7c12f14986ff22a2cd7ffb9a49340352` |

A rebuild does not produce the same PKG bytes: `create-gp4` writes the build
volume timestamp into `pkg.gp4`, and `eboot.bin` contains the compile date.
The checksum above belongs to the PKG that was built and verified in this
commit.

`make verify` passed: PKG magic and type, 64 KiB alignment, `eboot.bin` and
`sce_sys/keystone` in the package tree, `param.sfo` and `icon0.png` in the PKG
entry table, the `TITLE`, `TITLE_ID`, `VERSION`, `APP_VER`, `CONTENT_ID` and
`CATEGORY` fields as above, and that the CONTENT_ID in the PKG header, the
`CONTENT_ID` in `param.sfo` and the pattern rules above all agree.

This is a host build. The application has **not** been run on a PS4. Nothing
in this repository proves that it starts, draws or exits on Orbis OS.

## Install on the console (manual step)

Target: PS4 Slim CUH-2116A, firmware 6.72, GoldHEN 2.4b16.5.

1. Copy `IV0000-KODI00001_00-KODIPS4NATIVE000.pkg` to the root of a USB drive
   that is formatted as exFAT or FAT32.
2. Plug the drive into the PS4 and start GoldHEN.
3. Open **Settings → GoldHEN → Package Installer**, select the PKG and install.
4. The application appears on the home screen as **KodiPS4 Native Test**.
5. Start it. Expected: the menu screen with the title, version and status.
6. Check: the screen is visible, the text is readable, the status line counts
   frames, the controller responds, CIRCLE returns from a sub-screen, and
   "Exit to PS4 menu" returns to the home screen.

If the screen stays black, record what `printf` wrote to the kernel log
(GoldHEN shows it in its log viewer) and report the last line.

## Layout

```
app/
  Makefile              build, package, verify
  src/main.c            application
  src/font8x8.h         8x8 bitmap font (public domain, see header)
  tools/make_icon0.py   icon0.png generator
  tools/check_pkg.py    PKG structure and metadata check
```

## License

The application is part of KodiPS4 and is licensed GPL-2.0-or-later, like the
rest of the repository. The font table is public domain. The OpenOrbis tools
are GPL-3.0; they are build tools and are not part of the PKG.
