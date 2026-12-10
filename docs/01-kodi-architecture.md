# 1. Kodi source and build architecture

Source: <https://github.com/xbmc/xbmc> (checked December 2026).

## 1.1 Language and size

- C++ (C++17 or later) with C and assembly parts. Core is roughly 3 million lines.
- Addons are Python 3 and C++ binary addons (shared objects).
- License: GPL-2.0-or-later (`LICENSE.md` and `LICENSES/GPL-2.0-or-later` upstream).
  See [06-licensing.md](06-licensing.md).

## 1.2 Build system

CMake (minimum 3.20, 3.30.6 on Windows). Main file: `CMakeLists.txt` at the repo root.

Key points that matter for a new platform:

1. `CORE_SYSTEM_NAME` selects the platform. `cmake/scripts/common/Platform.cmake` derives
   it from `CMAKE_SYSTEM_NAME` (lower case) unless it is set by hand.
2. For each platform there are four directories:
   - `cmake/scripts/<platform>/` — compiler settings, install rules, extra targets
   - `cmake/treedata/<platform>/` — file lists that select which source dirs are compiled
   - `cmake/installdata/<platform>/` — files copied into the build tree
   - `xbmc/platform/<platform>/` — platform implementation
3. `cmake/scripts/<platform>/Install.cmake` is included unconditionally at the end of the
   top-level `CMakeLists.txt`. A new platform must provide it.
4. Host build tools are built and run during the target build: `FlatC`,
   `JsonSchemaBuilder`, `TexturePacker`. They need a native compiler.
5. `tools/depends` is the cross-compile system for third-party libraries. It bootstraps a
   toolchain file and builds each library from `tools/depends/target/<lib>/`.
6. The final artefact is one executable plus a runtime tree (skins, system addons, `.so`
   libraries for binary addons). Kodi loads binary addons with `dlopen`.

Supported `CORE_SYSTEM_NAME` values today: `linux`, `windows`, `windowsstore`, `osx`,
`darwin_embedded` (iOS/tvOS), `android`, `freebsd`, `webos`, `wasm`.

**There is no console platform, no POSIX-without-X11 platform, and no platform without a
window system.** We must add one: `ps4`.

## 1.3 Required dependencies

From `CMakeLists.txt` (`required_deps`), plus platform extras:

```
ASS >= 0.15 | CrossGUID | Curl | Exiv2 | FFMPEG | FlatBuffers | Fmt | FreeType
FriBidi | Fstrcmp | HarfBuzz | Iconv | LibDvd | Lzo2 | OpenSSL >= 1.1 | PCRE2
NlohmannJSON >= 3.2 | Spdlog | Sqlite3 | TagLib >= 1.9 | TinyXML | TinyXML2 | ZLIB
```

Optional, and relevant to our feature list:

```
NFS >= 3.0 (libnfs) | SmbClient (libsmbclient) | MicroHttpd | Python | Bluray
LCMS2 | Plist | Iso9660pp | Udfread | CEC | UDEV | Alsa | PulseAudio | Pipewire
DBus | Avahi | MDNS
```

`core_require_dep()` is a hard error if a required library is missing. There is no
supported "build Kodi without libass" switch — the subtitle renderer is mandatory.

## 1.4 Platform abstraction layer

Kodi talks to the OS through five small interfaces. A port must implement them.

| Interface | Header | What the port must provide |
|---|---|---|
| `CPlatform` | `xbmc/platform/Platform.h` | Startup stages, service registration, temp paths, locale, power management |
| `CWinSystemBase` | `xbmc/windowing/WinSystem.h` | Create/destroy window, resolutions, refresh rates, vsync, input hookup, screen saver |
| `CRenderSystemBase` | `xbmc/rendering/RenderSystem.h` | Shader compile, textures, clipping, present, screenshot |
| Audio sink | `xbmc/cores/AudioEngine/Sinks/` | One `IAESink` implementation (open, add packets, drain, latency) |
| Video decoder + renderer | `xbmc/cores/VideoPlayer/` | `CDVDVideoCodec` (decode) and `CBaseRenderer` (YUV to RGB, overlay) |

Registration is explicit: each platform registers its concrete classes in
`CPlatform::InitStageOne()` and in the window system's `InitWindowSystem()` — for example
`CLinuxRendererGLES::Register()`, `CDVDVideoCodecDRMPRIME::Register()`,
`CRendererFactoryOpenGLES`. There is no probing. A missing registration means the class
does not exist at runtime.

Input: Kodi takes controllers through the `peripheral.joystick` binary addon, which uses
SDL. Keyboard and mouse come from the window system. There is no built-in gamepad code
in the core.

Filesystem: `xbmc/filesystem/` with `IFile` implementations. `posix/` is used on all
POSIX platforms (`File.cpp`, `Directory.cpp`, `stat`, `readdir`). Network VFS classes are
`SMBFile.cpp` (libsmbclient), `NFSFile.cpp` (libnfs) and `HTTPFile.cpp` (libcurl).

## 1.5 Consequences for the port

- We add `CORE_SYSTEM_NAME=ps4` and the four directories listed in 1.2.
- `tools/depends` is the correct place to cross-compile the 25 required libraries, but
  it has no `ps4` target. It must gain one, or we use a separate CMake toolchain file and
  build the libraries ourselves.
- Kodi's renderers use GLSL ES 1.00 **files** (`system/shaders/GLES/2.0/`, 37 files) plus a
  `#define` prefix that `CShader::LoadSource()` inserts after the `#version` line, and compile
  them at runtime with `glCompileShader`. This is the single largest technical risk on PS4.
  See [04](04-graphics-audio-video.md) and [10](10-shader-feasibility.md).
- Binary addons use `dlopen`. Orbis OS has no `dlopen` for arbitrary shared objects. See
  [02-orbis-platform.md](02-orbis-platform.md).
- Python addons need `CPython` built for Orbis with no dynamic extension modules.

## Sources

- <https://github.com/xbmc/xbmc/blob/master/CMakeLists.txt>
- <https://github.com/xbmc/xbmc/blob/master/cmake/README.md>
- <https://github.com/xbmc/xbmc/blob/master/cmake/scripts/common/Platform.cmake>
- <https://github.com/xbmc/xbmc/blob/master/tools/depends/README.md>
- <https://github.com/xbmc/xbmc/blob/master/xbmc/windowing/WinSystem.h>
