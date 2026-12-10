# 3. Dependencies: what Kodi needs and what the PS4 can give

Status legend:

- **Portable** — plain C/C++, uses only portable POSIX. Expected to build with the target
  toolchain after small changes. Not yet tested on the console.
- **Needs work** — known non-portable parts: Linux-only APIs, `dlopen`, sub-processes,
  64/32-bit assumptions, or build system work.
- **Problem** — a real blocker or a serious unknown.
- **Host only** — a build tool; runs on the development machine, never on the console.

## 3.1 Required libraries

| Library | Version in Kodi | Use in Kodi | PS4 status | Notes |
|---|---|---|---|---|
| FFmpeg | master, built from `tools/depends` | Demux, decode, resample | Needs work | Big build. Must disable `vaapi`, `vdpau`, `drm`, `v4l2`, `x11`, `alsa`, `pulse`, `sdl2`, `iconv` auto-detect. Software decode only at first. **Never** `--enable-nonfree`: it makes the binary unredistributable (see [06](06-licensing.md)) |
| libass | ≥ 0.15 | Subtitle rendering | Portable | Needs FreeType + FriBidi + HarfBuzz |
| FreeType | 2.x | Fonts, UI, libass | Portable | OpenOrbis ships FreeType headers and a sample |
| FriBidi | 1.x | Bidirectional text | Portable | Required for Persian/Arabic and Hebrew |
| HarfBuzz | 2.x+ | Text shaping | Portable | Required for correct Persian letter joining |
| Fontconfig | optional in Kodi | Font fallback for libass | Needs work | Reads config files and builds a cache. On Orbis, prefer a bundled `fonts.conf` pointing at `/app0/system/fonts` |
| libcurl | 7.x/8.x | HTTP, HTTPS, WebDAV | Needs work | Must build with OpenSSL and without `libidn2`/c-ares optional paths first. Uses `poll`, fine |
| OpenSSL | ≥ 1.1 | TLS, hashing | Needs work | Needs `no-asm` fallback and thread setup. AES is used by some addons; keep one version |
| SQLite3 | 3.x | Library databases, texture cache | Portable | Uses `mmap` and `fcntl`; both exist. Test WAL mode on `/data` |
| TinyXML / TinyXML2 | 2.x | Addon metadata, skin XML | Portable | |
| PCRE2 | 10.x | Regex | Portable | |
| nlohmann JSON | ≥ 3.2 | Header only | Portable | |
| spdlog / fmt | current | Logging, formatting | Portable | spdlog needs a working `std::chrono` and `thread_local` |
| TagLib | ≥ 1.9 | Music metadata | Portable | |
| Exiv2 | current | Image metadata | Needs work | Big C++ dependency. Kodi requires it, but a minimal build is possible |
| Lzo2 | 2.x | Decompression of skins and images | Portable | |
| libdvdread / libdvdnav | current | DVD playback | Portable | Can be stubbed out at first; no optical drive on the Slim to use it with anyway |
| CrossGUID | internal | UUIDs | Portable | |
| FlatBuffers | current | Generated message tables | Host + target | `flatc` is a host tool; the runtime header is header only |
| zlib | 1.2.x | Compression | Portable | |
| iconv | libc | Character set conversion | Problem | musl has iconv with UTF-8 and a limited legacy set. Kodi expects real conversions in subtitle and metadata paths. Test Persian/Windows-1256 files early |

## 3.2 Optional libraries that our feature list needs

| Library | Feature | PS4 status | Notes |
|---|---|---|---|
| libmicrohttpd | Kodi web server / remote app | Needs work | Needs `poll` and thread pools; likely fine. Low priority |
| libnfs | NFS sources | Portable | Pure sockets, no kernel mount, no root. Good candidate |
| libsmbclient (Samba) | SMB sources | **Problem** | Samba is a full suite: Kerberos, `mmap`, POSIX ACLs, Python build steps, ~200 MB of build tree. Not realistic to cross-compile first |
| libsmb2 | SMB2/3 alternative | Portable | LGPL-2.1, small, sockets only. Kodi has no `libsmb2` VFS, so this is a new file class — a justified replacement, see [05](05-component-matrix.md) |
| Python 3 | Python addons | **Problem** | Cross-compiling CPython is possible; `dlopen` of extension modules is not. Requires a static build with a frozen stdlib subset |
| libbluray / libaacs | Blu-ray | Problem | Not usable without disc support and keys. Drop |
| libcec | HDMI-CEC | Problem | Needs `/dev/cec`. Drop |
| lcms2 | Colour management | Portable | Optional; skip first |
| libplist | iOS/UPnP helpers | Portable | Optional |
| upnp (libupnpp) | UPnP browsing | Needs work | Sockets and `getifaddrs`; test |
| libudfread / libiso9660 | ISO images | Portable | Needs `mmap` and large-file seeks |

## 3.3 Build tools (host)

`flatc`, `json-schema-builder`, `TexturePacker` must be built for the host and run during
the target build. Kodi already does this for cross builds, so this works if our toolchain
file sets `CMAKE_CROSSCOMPILING` and `HOST_CAN_EXECUTE_TARGET=OFF`.

## 3.4 Graphics-path libraries (not Kodi dependencies)

These are new since the Phase 0 review. They are not in Kodi's dependency list; they belong
to the PS4 renderer ([10](10-shader-feasibility.md)).

| Library | Role | License | PS4 status |
|---|---|---|---|
| `opengnm` | `sceGnm*` API layer over the firmware `libSceGnmDriver` | MIT | Builds with OpenOrbis; author reports FW 9.00 hardware validation. 122 of 207 functions are stubs on retail |
| `opengnm-psbc` | SPIR-V → PS4 shader binary (Mesa NIR + ACO) | MIT | Host CLI and `libpsbc.orbis.a` for the console; author reports one GFX7 triangle on FW 9.00. **Host build fails at commit `28697f0` (tested, see [10](10-shader-feasibility.md) §10.6)** |
| `glslang` | GLSL ES → SPIR-V front end | BSD-3-Clause core | Portable C++; static link; no `dlopen` needed. **Takes ES 310 and newer only, so Kodi's ES 1.00 needs a source transform (tested)** |
| `vulkan-ps4` | Vulkan 1.0 ICD over opengnm | MIT | Not usable directly: Kodi has no Vulkan renderer |
| `PS4GL_GNM` | Small GLES-style driver over GNM | MIT | 7 commits, PS4 Pro demo only. Reference, not a dependency |

## 3.5 Cross-compiling strategy

Two options:

**A. Extend `tools/depends` with a `ps4` target.** Accurate to Kodi practice; upstreamable;
but it needs a new toolchain template and one Makefile per library.

**B. A separate build environment (own CMake toolchain file + build scripts for each
library), pointing Kodi at a sysroot through `-DDEPENDS_DIR=/opt/ps4-sysroot`.** Faster to
start, and Kodi honours `DEPENDS_DIR` and `CMAKE_PREFIX_PATH`.

Recommendation: start with option B to reduce risk, and move to A only if the port becomes
a candidate for upstream. Record that decision in the roadmap milestone PR.

The same option applies to the graphics-path libraries: `glslang` and `libpsbc` are built
once into the sysroot and linked statically into `eboot.bin`.

Libraries that must be built for the target before Kodi can configure:

```
zlib, sqlite3, openssl, curl, freetype, fribidi, harfbuzz, libass, ffmpeg,
taglib, exiv2, lzo2, pcre2, tinyxml2, expat, iconv (skip: use libc)
```

## Sources

- <https://github.com/xbmc/xbmc/blob/master/tools/depends/target/Makefile>
- <https://github.com/xbmc/xbmc/blob/master/docs/README.Linux.md>
- <https://ffmpeg.org/platform.html>
- <https://github.com/sahlberg/libnfs>
- <https://github.com/sahlberg/libsmb2>
