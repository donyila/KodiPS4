# 4. SDL, graphics, audio and media decode on PS4

This is the part that decides whether the port is possible. Read it before Phase 1.

## 4.1 SDL

`OpenOrbis/SDL-PS4` is port of SDL2 by znullptr that OpenOrbis ships with its SDL sample.
It has a PS4 video driver (`src/video/ps4/SDL_ps4video.c`) and a gamepad path.

Status: **partial, unverified**. Reports from real PS4 projects say the SDL2 video path
works for simple 2D. Audio, and texture streaming at 1080p60, are not proven.

For Kodi, SDL would only be useful for the joystick. Kodi's own window system is not SDL
on any platform: it has native backends per OS. So a Kodi PS4 port needs either

- a native window system + renderer (SDL is bypassed), or
- an SDL-based window system, which Kodi does not have and which would be a new abstraction
  layer nobody else maintains.

Recommendation: bypass SDL for graphics. Use `libScePad` directly for input.

## 4.2 Graphics: the central problem

Kodi renders everything with shaders, compiled at runtime:

- `xbmc/rendering/gles/RenderSystemGLES.cpp` and `xbmc/rendering/gl/` compile shader
  sources at startup and again for every video colour-space path.
- `xbmc/cores/VideoPlayer/VideoRenderers/` has several renderer families, each with its own
  GLSL, selected at runtime.
- Shader source strings are assembled at runtime from `#define` combinations (limited
  range, HDR, YUV matrix, texture format). The set is large.

On PS4 there are three graphics facts:

1. **Piglet** (`libScePigletv2VSH.sprx`) is the system OpenGL ES 2.0 / EGL 1.4
   implementation. On retail firmware the runtime shader compiler module
   (`libSceShaccVSH.sprx`) is **absent** — it exists only on devkit firmware. Calling
   `glCompileShader` fails with "Shader compiler not supported!".
2. Piglet is only available to apps in category **`gde`**, with about **768 MiB** of memory.
3. The only supported alternatives are (a) precompiled shaders, or (b) writing directly to
   GNM and compiling GLSL to GCN bytecode on the PC.

Existing homebrew takes one of these routes:

| Project | Route | Result |
|---|---|---|
| RetroArch PS4 | bundles the two devkit Piglet/SHACC modules | works, but redistributes Sony binaries |
| LÖVE PS4, Ship of Harkinian | copies those modules onto the console from another app | works, same legal issue |
| Stremio-PS4 | precompiled "swordfish" system shaders, 3 programs only | works, no general GL |
| opengnm / PS4GL_GNM | own GNM command emission plus an offline GLSL→GCN compiler | works for simple scenes |
| xash3d-fwgs | own GNM device + small GL shim with precompiled variants | works |

### What this means for Kodi

- **Bundling the Sony shader-compiler modules is not acceptable.** They are proprietary
  Sony code, and we would be redistributing them. It also forces `gde` and its 768 MiB.
- **Precompiled shaders alone are not enough.** Kodi generates its GLSL variants at
  runtime; we cannot enumerate them all without changing Kodi.
- Therefore a real port needs a **GLSL-to-GCN shader path** (offline compile, cached in the
  package) plus a build step that turns Kodi's shader strings into that path. This is a
  substantial piece of engineering and the main reason the roadmap puts graphics at the
  go/no-go gate.

Two smaller but real issues:

- Piglet forces 1920x1080 output and rejects other resolutions at swap. It has no
  `glBlitFramebuffer`, no VAOs and no MSAA. Kodi uses framebuffer objects heavily.
- Kodi's renderer expects GLES 2.0 as a minimum and some GLES 3 features for newer paths.
  Piglet reports GLES 2.0 only.

## 4.3 Audio

`libSceAudioOut` is the only output:

- `sceAudioOutOpen(0xff, SCE_AUDIO_OUT_PORT_TYPE_MAIN, 0, grain, 48000, format)`
- 48 kHz on the main port. S16 stereo or 8-channel.
- Grain-based: you submit `grain` frames at a time, and blocking on submit provides the
  clock.

Kodi's `IAESink` interface maps well: `Open`, `GetSpace`, `AddPackets`, `GetDelay`,
`Drain`. A new sink `SinkAudioOut` in `xbmc/cores/AudioEngine/Sinks/` is enough, with
resampling to 48 kHz in the sink or by telling the engine the device rate.

Passthrough (AC3/DTS bitstream) is **not** exposed by `libSceAudioOut`. Kodi's
pass-through paths must be reported as unsupported.

## 4.4 Video decode

| Option | API | Codecs | Reality |
|---|---|---|---|
| Software | FFmpeg on 8 Jaguar cores at 1.6 GHz | H.264, HEVC, VP9, AV1 | Realistic at 720p, marginal at 1080p. Kodi's software decoder is well optimised for x86 (SSE) |
| Hardware, player | `libSceAvPlayer` | MP4/H.264, HLS; timed text | Used by PS4-IPTV-Player and MediaPlayer4PS4. **Does not fit Kodi's player**: it owns the clock, the buffers and the presentation. It is a whole player, not a decoder |
| Hardware, decoder | `libSceVideodec2` | H.264; HEVC on some firmware/Pro | Memory-based decode with GPU compute queues. Used by Moonlight-PS4, OpenNOW-PS4. Undocumented, firmware-specific, no public headers in OpenOrbis |

Consequence: hardware decode is a **later, optional** milestone, and it is a decoder
replacement (`CDVDVideoCodecPS4`), not a build flag. Software decode must work first.

There is no video **output** path inside the system libraries for Kodi's needs: decoded
frames arrive as NV12/I420 in memory, and we must convert YUV to RGB ourselves. Homebrew
does this with SSE2 at about 4 ms per 1080p frame, which fits in a 60 Hz budget.

## 4.5 Subtitles and Persian

Kodi renders subtitles with libass (`CDVDSubtitlesLibass`). The chain is:

```
SRT/ASS file -> iconv to UTF-8 -> libass -> FriBidi (bidirectional)
             -> HarfBuzz (Arabic shaping) -> FreeType (glyphs) -> RGBA images -> renderer
```

So Persian works **if and only if**:

1. FriBidi and HarfBuzz are built into libass. They are required dependencies, so yes.
2. A font with Persian glyphs is available. Kodi's default skin font is a Latin subset.
   The port must ship a Persian-capable font (for example Vazirmatn, OFL) and provide a
   fontconfig configuration that includes it, plus an RTL-aware font fallback chain.
3. `iconv` handles the source encoding. Most Persian subtitle files are UTF-8; legacy
   Windows-1256 files are the risk (see [03](03-dependencies.md), iconv row).
4. The renderer can draw many small alpha-blended quads. Fine at 1080p.

RTL layout of the *user interface* is a separate matter: Kodi's Persian UI translation
exists, but the skin itself is left-to-right. That is a Kodi limitation on all platforms,
not a port problem.

## 4.6 Memory budget

Kodi on a desktop typically uses 300–600 MiB resident with a large library. The two
categories are 4.5 GiB (`gd`) and 768 MiB (`gde`). If we avoid Piglet, we can use `gd` and
memory is not the constraint. That is another argument for the own-GNM route.

## Sources

- <https://github.com/OpenOrbis/SDL-PS4/blob/master/src/video/ps4/SDL_ps4video.c>
- <https://www.psx-place.com/threads/opengl-es-implementation-on-the-ps4-write-up-provided-by-flatz.21600>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/issues/181>
- <https://github.com/markabrazuk336-maker/PS4GL_GNM>
- <https://github.com/iHaiDeeZ/OpenNOW-PS4/blob/main/ps4/README.md>
- <https://github.com/libretro/RetroArch/blob/master/audio/drivers/ps4_audio.c>
- <https://github.com/Rissx223/PS4-IPTV-Player>
- <https://github.com/Navinas3460/Stremio-PS4/blob/main/docs/ARCHITECTURE.md>
