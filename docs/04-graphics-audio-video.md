# 4. SDL, graphics, audio and media decode on PS4

This is the part that decides whether the port is possible. Read it before Phase 1.

The graphics section was rewritten after the Phase 0 review. The full shader analysis is
in [10-shader-feasibility.md](10-shader-feasibility.md). This document keeps the summary.

## 4.1 SDL

`OpenOrbis/SDL-PS4` is a port of SDL2 by znullptr that OpenOrbis ships with its SDL sample.
It has a PS4 video driver (`src/video/ps4/SDL_ps4video.c`) and a gamepad path.

Status: **partial, unverified**. Reports from real PS4 projects say the SDL2 video path
works for simple 2D. Audio, and texture streaming at 1080p60, are not proven. **Nothing in
this project has tested SDL on any console.**

For Kodi, SDL would only be useful for the joystick. Kodi's own window system is not SDL on
any platform: it has native backends per OS. A Kodi PS4 port needs either

- a native window system + renderer (SDL is bypassed), or
- an SDL-based window system, which Kodi does not have.

Recommendation: bypass SDL for graphics. Use `libScePad` directly for input.

## 4.2 Graphics: what Kodi actually asks for

Three facts about Kodi's graphics, all checked in the source (December 2026):

1. Kodi's GLES renderers do not generate GLSL in C++ strings. The shaders are **files**:
   `system/shaders/GLES/2.0/`, 37 files, each starting with `#version 100` and using
   `precision mediump float`, `varying`, `texture2D`, `gl_FragColor`. This is GLSL ES 1.00.
2. The variant selection is done with a **`#define` prefix**, not by rewriting the shader.
   `CShader::LoadSource(filename, prefix)` (`xbmc/guilib/Shader.cpp`) reads the file, finds the
   `#version` line and inserts the prefix right after it. `AppendSource` and `InsertSource`
   then splice in small helper files (`gles_tonemap.frag`, `gles_dither_body.frag`,
   `gles_dither_uniforms.frag`).
3. Compilation happens through the normal GL calls: `CGLSLVertexShader::Compile()` →
   `glCreateShader` / `glShaderSource` / `glCompileShader`; `CGLSLShaderProgram::CompileAndLink()`
   → `glCreateProgram` / `glAttachShader` / `glLinkProgram`; `Enable()` → `glUseProgram` and
   `glValidateProgram`.

So the shader problem has a shape: **a finite file set, a large but enumerable set of define
combinations, and one narrow interception point (`CShader` / the GL shader calls).** Phase 0
described the set as impossible to enumerate. That was too pessimistic and is corrected here.
It is still large: the video path builds defines from pixel format, colour primaries,
transfer function, tone mapping, dithering and 10-bit flags.

## 4.3 The three ways to get shaders on a retail PS4

1. **Piglet** (`libScePigletv2VSH.sprx`) is the system OpenGL ES 2.0 / EGL 1.4
   implementation. On retail firmware the runtime shader compiler module
   (`libSceShaccVSH.sprx`) is reported to be absent; it exists on devkit firmware. Calling
   `glCompileShader` is then reported to fail with "Shader compiler not supported!".
   Piglet is also reported to run only for apps in category **`gde`** (about 768 MiB).
   **Status: unverified on our console.** The reports come from the flatz write-up, OpenOrbis
   issue #181 and ports that work around it. Phase 1 does not test Piglet; Phase 4 would.
2. **Precompiled shaders + own GNM renderer.** Compile the GLSL at build time into PS4 shader
   binaries, ship them, and map the runtime source to a binary by hash.
3. **Runtime compile + own GNM renderer.** Link a GLSL front end (glslang) and a SPIR-V →
   GCN back end (`opengnm-psbc`) into the app and compile on the console, with a cache on
   `/data`.

Bundling the two Sony modules is not acceptable: they are proprietary Sony code, and
redistributing them would put Sony binaries in our package. See
[06-licensing.md](06-licensing.md) §6.4. This rules out the route RetroArch, LÖVE and Ship of
Harkinian take.

### What existing projects give us

| Project | What it really is | Reusable? | Limit for us |
|---|---|---|---|
| **opengnm** (MIT) | A clean rewrite of the `sceGnm*` / `sceGpa*` API (207 functions). On real hardware it forwards to the firmware `libSceGnmDriver`. The author's plan states that **122 of 207 functions are stubs on retail firmware** and about 85 have real implementations. | Yes, as the GNM API layer: draw, dispatch, shader bind, submit, init, compute queue, VGT, validate | Not a renderer. No textures-from-Kodi, no state cache, no GL. Firmware init sequences are firmware-specific. Validated by its author on FW 9.00, **not on 6.72**. |
| **opengnm-psbc** (MIT) | A SPIR-V → PS4/PS5 shader-binary compiler built on Mesa 26.2.0 (NIR + ACO). Ships `libpsbc` as a C library and cross-compiles to `libpsbc.orbis.a` with OpenOrbis (477 objects). Author reports **hardware validation: VS+PS on FW 9.00, GFX7, triangle at 60 fps for 600 frames**. | Yes, as the shader back end | Primary target is PS5. GFX7 is "supported for compatibility". One triangle is not Kodi. Not tested on 6.72. |
| **vulkan-ps4** (MIT) | Vulkan 1.0 ICD over opengnm, with runtime SPIR-V → GCN compilation. | Only indirectly | Kodi has **no Vulkan renderer**. Nothing to plug it into. |
| **PS4GL_GNM** (MIT) | A small GLES-style driver over GNM with its own **host-side** GLSL → GCN compiler on LLVM. Runs in `gd`. Created November 2026, 7 commits. Demo cube at 60 fps on a **PS4 Pro**. | Worth reading, not worth depending on | Very young, no base-model validation, no Kodi coverage, no GLES state semantics that Kodi needs |
| **OpenOrbis `graphics` sample** | A **CPU-drawn framebuffer** copied into a `libSceVideoOut` buffer (Mandelbrot). It uses no GNM and no shaders. | As a VideoOut/flip reference only | It is not evidence that GPU rendering works |
| **OpenOrbis `piglet` sample** | Piglet/EGL path. | Only for the Piglet question | Needs `gde` and devkit shader compiler on retail |

**What a working sample proves and does not prove.** The opengnm triangle proves that PM4
submission and one compiled shader pair reach the GPU on one firmware. It does not prove that
Kodi's 37 shader files compile through ACO, that the resulting binaries have the register and
resource layout Kodi's renderer expects, that the GL state semantics Kodi depends on can be
emulated, or that any of it works on 6.72. Those are Phase 4 questions with a spike plan in
[10](10-shader-feasibility.md).

## 4.4 What the port must provide besides shaders

`glCompileShader` is the visible part. The bigger part is the GL subset that Kodi's GUIL
renderer and video renderers call. From the renderer sources, that includes at least:
buffers and vertex attributes (`glGenBuffers`, `glVertexAttribPointer`, `glDrawElements`),
textures (`glTexImage2D`, `glTexSubImage2D`, `glPixelStorei`, `glGenerateMipmap`),
framebuffer objects (Kodi renders the GUI and video through FBOs),
state (`glEnable`, `glBlendFunc`, `glScissor`, `glViewport`, `glDepthMask`),
uniforms (`glGetUniformLocation`, `glUniform*`), and `glReadPixels` for screenshots.

Every one of these maps onto GNM only through our own code: GNM has no GL state machine, no
FBO objects and no `glReadPixels`. This work is larger than the shader compiler work, and it
is the reason Phase 4 is 3–6 months and not 3–6 weeks.

## 4.5 Audio

`libSceAudioOut` is the only output. The exact form, from the OpenOrbis `audio-wav` sample:

```c
sceUserServiceInitialize(NULL);
sceAudioOutInit();
audio = sceAudioOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM,   /* user id */
                        ORBIS_AUDIO_OUT_PORT_TYPE_MAIN,      /* port   */
                        0,                                   /* index  */
                        256,                                 /* grain in frames */
                        48000,                               /* rate   */
                        ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO);
sceAudioOutOutput(audio, NULL);      /* block until the previous grain is played */
sceAudioOutOutput(audio, pSample);   /* submit one grain */
```

Correction to Phase 0: the first argument is a **user id**, not a magic `0xff`. Phase 0
wrote `sceAudioOutOpen(0xff, …)`, which hid that. `ORBIS_USER_SERVICE_USER_ID_SYSTEM` is the
value the sample uses.

Still unverified: which grain sizes other than 256 are accepted without crackle, whether 8
channels works, and the real latency. Phase 1 test `t_audio` measures this.

Passthrough (AC3/DTS bitstream) is **not** exposed by `libSceAudioOut`. Kodi's passthrough
paths must be reported as unsupported.

Kodi's `IAESink` interface (`Open`, `GetSpace`, `AddPackets`, `GetDelay`, `Drain`) maps well.
A new sink `SinkAudioOut` in `xbmc/cores/AudioEngine/Sinks/` is enough, with resampling to
48 kHz in the sink or by telling the engine the device rate.

## 4.6 Video decode

| Option | API | Codecs | Reality |
|---|---|---|---|
| Software | FFmpeg on 8 Jaguar cores at 1.6 GHz | H.264, HEVC, VP9, AV1 | Realistic at 720p, marginal at 1080p. Kodi's software decoder is tuned for x86 (SSE) |
| Hardware, player | `libSceAvPlayer` | MP4/H.264, HLS; timed text | Used by PS4-IPTV-Player and MediaPlayer4PS4. **Does not fit Kodi's player**: it owns the clock, the buffers and the presentation. It is a whole player, not a decoder |
| Hardware, decoder | `libSceVideodec2` | H.264; HEVC on some firmware/Pro | Memory-based decode with GPU compute queues. Used by Moonlight-PS4, OpenNOW-PS4. Undocumented, firmware-specific, no public headers in OpenOrbis |

Consequence: hardware decode is a **later, optional** milestone, and it is a decoder
replacement (`CDVDVideoCodecPS4`), not a build flag. Software decode must work first.

Decoded frames arrive as NV12/I420 in memory, and the port must convert YUV to RGB with a
shader (or on the CPU). The "about 4 ms per 1080p frame with SSE2" number from Phase 0 is a
report from other homebrew, **not a measurement of ours**.

## 4.7 Subtitles and Persian

Kodi renders subtitles with libass (`CDVDSubtitlesLibass`). The chain is:

```
SRT/ASS file -> iconv to UTF-8 -> libass -> FriBidi (bidirectional)
             -> HarfBuzz (Arabic shaping) -> FreeType (glyphs) -> RGBA images -> renderer
```

So Persian works **if and only if**:

1. FriBidi and HarfBuzz are built into libass. They are required dependencies.
2. A font with Persian glyphs is available. Kodi's default skin font is a Latin subset. The
   port must ship a Persian-capable font (for example Vazirmatn, OFL) and provide a
   fontconfig configuration that includes it, plus an RTL-aware fallback chain.
3. `iconv` handles the source encoding. Most Persian subtitle files are UTF-8; legacy
   Windows-1256 files are the risk (see [03](03-dependencies.md), iconv row).
4. The renderer can draw many small alpha-blended quads. Fine at 1080p, once the renderer
   exists.

RTL layout of the *user interface* is a separate matter: Kodi's Persian UI translation exists,
but the skin is left-to-right. That is a Kodi limitation on all platforms, not a port problem.

## 4.8 Memory budget

Kodi on a desktop typically uses 300–600 MiB resident with a large library. The two
categories are about 4.5 GiB (`gd`) and about 768 MiB (`gde`). If we avoid Piglet, we can use
`gd` and memory is not the constraint. The `gd` and `gde` numbers are community reports; Phase
1 test `t_mem` measures them on this console.

## Sources

- <https://github.com/xbmc/xbmc/tree/master/system/shaders/GLES/2.0> (37 files, checked via the GitHub API)
- <https://github.com/xbmc/xbmc/blob/master/xbmc/guilib/Shader.cpp>
- <https://github.com/xbmc/xbmc/blob/master/xbmc/cores/VideoPlayer/VideoRenderers/VideoShaders/YUV2RGBShaderGLES.cpp>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/blob/master/samples/audio-wav/audio-wav/main.cpp>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/blob/master/samples/graphics/graphics/main.cpp>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/issues/181>
- <https://github.com/PS4-OpenGNM/opengnm>
- <https://github.com/PS4-OpenGNM/opengnm-psbc>
- <https://github.com/PS4-OpenGNM/vulkan-ps4>
- <https://github.com/markabrazuk336-maker/PS4GL_GNM>
- <https://www.psx-place.com/threads/opengl-es-implementation-on-the-ps4-write-up-provided-by-flatz.21600>
- <https://www.psx-place.com/threads/ps4-piglet-opengl.21600>
