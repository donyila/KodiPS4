# 2. OpenOrbis and Orbis OS: capabilities and limits

Sources: OpenOrbis toolchain repository, SDL-PS4, ps4libdoc symbol dumps, and reports from
PS4 homebrew projects (RetroArch, xash3d-fwgs, love-ps4, shipofharkinian, Stremio-PS4,
PS4GL_GNM, opengnm).

## 2.1 What OpenOrbis provides

| Component | What it gives us |
|---|---|
| Clang + lld | Compiler for x86_64 with the Orbis ABI |
| musl libc fork | Static C library (`OpenOrbis/musl`) |
| libcxx fork | Static C++ standard library, `std::thread`, `std::mutex` support |
| Header and stub libraries | `libkernel`, `libScePad`, `libSceUserService`, `libSceVideoOut`, `libSceAudioOut`, `libSceNet`, `libSceFios2`, `libSceGnmDriver`, `libSceAvPlayer`, `libSceVideodec2`, and more |
| `orbis-lib-gen` | Builds new stub libraries for symbols not yet wrapped |
| `create-eboot`, `create-fself` | Produce `eboot.bin` (fake SELF) from an Orbis ELF |
| `create-gp4`, LibOrbisPkg | Produce `param.sfo` and a fake PKG |
| Samples | Hello world, SDL2 sample, freetype sample, graphics sample |

Header coverage is incomplete. Any function not in the headers can still be called through
a self-made stub generated from ps4libdoc symbol tables, but nothing is verified.

## 2.2 Orbis OS facts that change the design

1. **Not Linux.** Orbis is derived from FreeBSD 9. There is no `/proc`, no `/sys`, no
   udev, no DRM/KMS, no ALSA, no PulseAudio, no V4L2, no VAAPI, no X11, no Wayland.
2. **Static linking only.** The application is one `eboot.bin` plus PRX modules. There is
   no `dlopen` of arbitrary `.so` files. Modules are loaded with
   `sceKernelLoadStartModule()` and must be signed or fSELF.
3. **No `fork`/`exec`.** Child processes are not a supported model. Kodi calls `system()`
   and spawns helpers in a few optional paths (for example some addon and Python paths).
   These must be disabled, not emulated.
4. **Sandboxed paths.** The app sees `/app0` (its own package), `/data` (shared writable,
   persistent), `/temp0`, and the USB mounts `/mnt/usb0` … `/mnt/usb7`. `/data` is the only
   reliable writable location for the userdata tree.
5. **Memory depends on the app category.**
   - Category `gd` (normal game/app): about 4.5 GiB of usable memory.
   - Category `gde`: about 768 MiB.
   The system GLES library Piglet only runs in `gde`. Orbis sets the category in the
   package project file. This creates a direct trade-off: Piglet or memory.
6. **GPU access.** `libSceGnmDriver` is the native command API (PM4 packets). There is no
   supported OpenGL or Vulkan driver. `opengnm` (OpenGNM) re-implements the `sceGnm*` API
   over the firmware and works with OpenOrbis; `PS4GL_GNM` provides a small GLES-style
   driver with an offline GLSL-to-GCN compiler.
7. **Audio.** `libSceAudioOut` only. One output rate (48 kHz) on the main port, S16,
   stereo or 8-channel. There is no device enumeration and no mixer device.
8. **Input.** `libScePad` gives raw DualShock 4 reports: buttons, sticks, touchpad, light
   bar. `libSceUserService` gives the signed-in user. OpenOrbis provides `libScePad` and
   SDL-PS4 provides a gamepad mapping.
9. **Networking.** BSD sockets through musl/libkernel, DNS through the system resolver.
   TLS must come from a library we build (OpenSSL), not from the system.
10. **File I/O.** `open`, `read`, `stat`, `readdir`, `mmap` exist. `inotify` does not.
    `epoll` does not. `select`/`poll` exist.
11. **Time and threads.** `pthread` is provided and works. The default thread stack is
    64 KiB unless the code sets it; Kodi threads and the shader compiler need more.
12. **No debugger.** v0.6 of the toolchain plans debug tools. Until then, debugging is
    `printf` to klog plus GoldHEN's log viewer.

## 2.3 Toolchain status

The project calls itself beta. Its roadmap still lists "finalize GPU rendering support"
for v0.7 and "stable release" for v1.0. Treat every graphics claim as unproven until
tested on the target console.

## 2.4 Version-specific notes for our target

- Firmware 6.72 with GoldHEN 2.4b16.5 installs fake PKGs through Debug Settings or the
  GoldHEN package installer. This is the standard path; no devkit is needed.
- Symbol availability is firmware-dependent. ps4libdoc has per-firmware dumps; we must
  check every symbol we use against the 6.72 dump.
- `libSceVideodec2` exports `sceVideodec2CreateHevcDecoder` on some firmware versions and
  not on others. Console reports disagree on whether the Slim can decode HEVC in hardware.

## Sources

- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain>
- <https://github.com/OpenOrbis/SDL-PS4>
- <https://github.com/OpenOrbis/musl>
- <https://github.com/OpenOrbis/LibOrbisPkg>
- <https://github.com/PS4-OpenGNM/opengnm>
- <https://github.com/markabrazuk336-maker/PS4GL_GNM>
- <https://github.com/idc/ps4libdoc>
