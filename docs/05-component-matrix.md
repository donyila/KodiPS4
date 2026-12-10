# 5. Component matrix: reuse, port or replace

Rule 3 of the project says: do not replace a Kodi component without technical
justification. This table is that justification, written before any code exists. Every
"replace" entry needs a matching note in `docs/decisions/` when its phase starts.

## 5.1 Reuse without change

| Component | Why |
|---|---|
| `xbmc/settings`, `xbmc/interfaces`, `xbmc/addons` (metadata), `xbmc/utils` | Portable POSIX/C++ |
| `xbmc/guilib` (UI toolkit), skin engine, Estuary skin | Platform-neutral, draws through the renderer interface |
| `xbmc/music`, `xbmc/video` (library scanners, databases, NFO) | Platform-neutral. Only the filesystem and codec layers vary |
| `xbmc/cores/VideoPlayer/DVDCodecs` (FFmpeg video and audio decoders) | Software decode is portable |
| `xbmc/cores/VideoPlayer/DVDSubtitles` + libass | Portable; gives Persian support for free |
| `xbmc/pictures`, `xbmc/programs`, `xbmc/messaging` | Platform-neutral |
| `xbmc/network` (HTTP API, upnp client) | Sockets only |
| `xbmc/input` keyboard mapping, `CInputManager` action mapping | Reused; we only feed it events |
| `xbmc/filesystem/{posix,nfs,http}` | POSIX and sockets |

## 5.2 Port: new platform code, no Kodi component removed

| Need | What we add | Basis |
|---|---|---|
| Platform bootstrap | `xbmc/platform/ps4/` (`CPlatformOrbis`, `PlatformOrbis.cpp`) | Copy the shape of `xbmc/platform/linux`, minus X11/DBus |
| Windowing | `xbmc/windowing/ps4/WinSystemPS4` over `libSceVideoOut` | New; models `WinSystemGbm` (no desktop) |
| Renderer | `xbmc/rendering/gnm/` implementing `CRenderSystemBase` | New. Closest existing: `rendering/gles` |
| Screenshot | `CScreenshotSurfaceGNM` | New, small |
| Audio sink | `xbmc/cores/AudioEngine/Sinks/SinkAudioOut` | New. Interface already fits |
| Input | `CPeripheralProviderPS4` emitting Kodi actions from `libScePad` | Replaces the SDL joystick addon for this platform |
| Filesystem | `xbmc/filesystem/OrbisStorage` for USB and `/data` path mapping | Thin layer over POSIX |
| Build system | `cmake/scripts/ps4/`, `cmake/treedata/ps4/`, `cmake/installdata/ps4/` | Required by `CMakeLists.txt` |
| Packaging | `create-gp4` project, `param.sfo`, `icon0.png` | Not a Kodi component |

## 5.3 Replace, with technical justification

| Kodi component | Replacement | Justification |
|---|---|---|
| `CRenderSystemGL` / `CRenderSystemGLES` | `CRenderSystemGNM` (new), registered in `InitWindowSystem`, plus a GL-subset shim over GNM | Orbis has no GL driver usable by homebrew in `gd`. Piglet is reported to be `gde`-only and to have no shader compiler on retail firmware. Keeping GLES would force redistribution of Sony modules, which we reject on legal grounds. The shim must cover buffers, textures, FBOs, state and `glReadPixels` (see [04](04-graphics-audio-video.md) §4.4) |
| `CLinuxRendererGLES` (video renderer) | `CRendererGNM` with NV12/I420 → RGB conversion | Same reason. A CPU YUV→RGBA conversion at 1080p costs about 4 ms/frame on PS4 |
| `CSMBFile` (libsmbclient) | `CSMB2File` on libsmb2 | Samba pulls Kerberos, Python build steps, POSIX ACL emulation and ~200 MB of sources into a musl/Orbis cross build. libsmb2 gives SMB2/3 over plain sockets and is LGPL-2.1, compatible with GPL. **The option of keeping libsmbclient stays open** and is re-evaluated in Phase 7 |
| `peripheral.joystick` binary addon | Native PS4 provider | Binary addons need `dlopen`, which Orbis does not offer |
| Runtime GLSL compile (`glCompileShader` in `CShader`) | GLSL → SPIR-V (glslang) → PS4 shader binary (`opengnm-psbc`), or a build-time shader cache keyed by source hash | No Sony shader compiler is available to homebrew. Both replacements are MIT/BSD and static-linkable. Decision and spike plan: [10](10-shader-feasibility.md) |
| `CProcessInfo` helpers that spawn processes | Removed for `TARGET_PS4` | No `fork`/`exec` |

## 5.4 Disabled for Phase 1, re-evaluated later

| Component | Reason | Re-evaluation |
|---|---|---|
| Python addons | No `dlopen` for `.so` extensions; static CPython build is a project of its own | Phase 8 |
| Binary addons (PVR, audio encoders, visualisations) | Same `dlopen` problem | Phase 8, or never |
| Blu-ray / DVD drive support | Slim has no optical drive | Never |
| HDMI-CEC | No `/dev/cec` | Never |
| Passthrough audio (AC3/DTS) | `libSceAudioOut` is PCM only | Phase 6 note |
| HDR | `libSceVideoOut` HDR exists but Kodi's HDR paths need shader work | Phase 9 |

## 5.5 The graphics decision is now two decisions

Phase 0 treated "own GNM renderer" as one choice. It is two: (a) the GNM renderer and the GL
subset, and (b) how shaders become GPU programs. For (b) there are now three candidates, and
the choice is made by measurement in Phase 4, not here:

- **A. Build-time cache.** Enumerate the shader source + define sets, transform ES 1.00 to
  ES 3.10, compile with `glslang -G` + `opengnm-psbc -4`, ship a hash index, look up at runtime.
  The transform is mandatory: glslang rejects `#version 100` for SPIR-V.
- **B. Runtime compile.** Link `glslang` + `libpsbc` into the app, compile on demand, cache
  to `/data`.
- **C. Hand-written fixed shader set.** Only if A and B fail on Kodi's real shaders.

See [10-shader-feasibility.md](10-shader-feasibility.md).

## 5.6 The other contested decision

Hardware video decode. Two routes exist and neither is a build flag:

- `libSceAvPlayer` is a complete player (its own clock, its own presentation). Using it
  would bypass `CVideoPlayer`, which is the heart of Kodi. Rejected for the core player.
- `libSceVideodec2` is a real decoder but undocumented, has no OpenOrbis headers, is
  H.264-only on the Slim in most reports, and needs GPU compute queues.

Decision: software decode is the supported path. `CDVDVideoCodecPS4` over `libSceVideodec2`
is an optional Phase 8 experiment, and it must fall back to FFmpeg when it fails. This is
the same fail-safe pattern OpenNOW-PS4 uses.
