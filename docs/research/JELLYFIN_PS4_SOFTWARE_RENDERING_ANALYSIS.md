# JellyFin-PS4 Software Rendering Analysis for KodiPS4

Status: investigation and documentation only.
Author: Freebuff (agent).
Date: 2026-12-13.
Repository: `donyila/KodiPS4`, branch `freebuff/75ba26ef615539573c3c7a6d`.

Evidence labels used in this document:

- **[V]** Verified from source code, build files, or a real console report.
- **[I]** Interpretation or reasoned conclusion from verified facts.
- **[H]** Hypothesis that needs a test on hardware.
- **[U]** Unknown; source inspection cannot answer it.

No Kodi source code, build script, toolchain, stage, asset, or PKG was changed
to produce this report. JellyFin-PS4 source was read only; no code was copied.

## 1. Executive summary

JellyFin-PS4 draws its whole user interface on the CPU into one cached RGBA
canvas (1280x720). Once per frame it copies that canvas into one of two
write-combined VideoOut buffers and calls `sceVideoOutSubmitFlip`. There is no
GPU, no OpenGL, no Vulkan, and no shader. Text uses stb_truetype glyph bitmaps.
Images use stb_image, cached scaled copies, and optional mipmapped bilinear
sampling. Blending is integer per-pixel alpha in memory. [V]

This is the same class of presentation path that KodiPS4 Main and Stage B
already run on firmware 6.72: direct memory, two registered VideoOut buffers,
`sceVideoOutSubmitFlip`, and a flip event queue. [V] The JellyFin buffer format
constant and tiling mode are identical to KodiPS4 Main (`0x80000000`, tiling 1).
[V]

Kodi's GUI is not a small immediate-mode 2D API. It is a retained scene of
controls that render through `CGUITexture`, `CGUIFontTTF`, and
`CRenderSystemBase`, with clipping, stencil masks, orientation, diffuse
overlays, texture atlases, and GLSL shaders. [V] JellyFin provides a useful
reference for the presentation layer and for a few CPU primitives. It does not
provide a drop-in Kodi GUI renderer. [I]

A software-rendered Kodi GUI looks technically feasible at 1280x720 with dirty
regions, using an intermediate CPU framebuffer and a separate VideoOut
presenter. A full 1920x1080 redraw every frame is a performance risk on the
Jaguar CPU. [I]/[H] Firmware 6.72 compatibility of the GUI-only subset is
plausible because the needed APIs are already proven there by KodiPS4, but it is
not tested. [H]

Recommended approach: **Strategy C, an intermediate CPU framebuffer**, built as
a Kodi-specific software render system (Strategy B's interfaces) plus a separate
PS4 presentation layer. Use JellyFin as an architectural reference only, not as
copied code. [I]

## 2. Repositories and source files inspected

### 2.1 JellyFin-PS4

- URL: `https://github.com/jw-notes/JellyFin-PS4`
- Commit inspected: `97747882698f621115d4f9a66b3944dd5eed4482`
  ("Release 1.17").
- License: GPL-3.0-or-later, plus additional terms in `NOTICE`.
- Firmware statement: README badge "HEN 13.52 / 14.00"; "A PS4 that runs
  homebrew (GoldHEN), on firmware 13.52 or 14.00." [V]

Files read in full or in relevant part:

| File | Lines | What it holds |
|---|---|---|
| `source/platform.h` | 96 | `WIDTH=1280`, `HEIGHT=720`, drawing API declarations |
| `source/platform_ps4.cpp` | 128 | VideoOut, direct memory, flip, input, canvas, present |
| `source/render.cpp` | 38 | fonts, glyph cache, clear, rect, blend, text |
| `source/art.cpp` | 211 | image decode, cache, scale, blend, mip/bilinear |
| `source/art.h` | 37 | artwork API |
| `source/ui_view.cpp` | 1126 | screen composition, layout, animation |
| `source/app.h` | 190 | app model, settings, page state |
| `NOTICE`, `LICENSE` | - | licence and attribution terms |
| `README.md` | - | platform, firmware, build layout |

Not read in depth: networking, auth, playback, Live TV, subtitles, updater.
They do not change the GUI rendering conclusions. [V]

### 2.2 Kodi (upstream)

- URL: `https://github.com/xbmc/xbmc`
- Commit inspected: `d1c9a259827f557d09125be1ae1f6d0c8ca49902`
  (shallow clone, December 2026).
- License: GPL-2.0-or-later.

Files read:

| File | Key lines | What it holds |
|---|---|---|
| `xbmc/rendering/RenderSystem.h` | 42-150 | `CRenderSystemBase`, the render backend contract |
| `xbmc/guilib/GUITexture.h` | 70-300 | `CGUITexture`, `Begin/Draw/End`, `DrawQuad` |
| `xbmc/guilib/GUITextureGL.cpp` | 24-156 | GL texture backend, `glDrawElements` |
| `xbmc/guilib/GUIFontTTF.h` | 85-345 | font glyph cache and text layout |
| `xbmc/guilib/GUIFontTTFGL.cpp` | 59-298 | glyph atlas upload and draw |
| `xbmc/guilib/Texture.h` | 30-140 | `CTexture` CPU pixels and upload |
| `xbmc/guilib/TextureBase.h` | 52-60 | `GetPixels`, `GetPitch` |
| `xbmc/rendering/gles/RenderSystemGLES.h` | 93-208 | GLES backend and shader methods |
| `xbmc/windowing/GraphicContext.h` | 1-200 | clip, viewport, resolution, UI scaling |
| `xbmc/windowing/WinSystem.h` | 60-160 | window system contract |
| `xbmc/guilib/GUIControl.cpp` | 197 | `CGUIControl::DoRender` |
| `xbmc/guilib/GUIWindow.cpp` | 351 | `CGUIWindow::DoRender` |
| `xbmc/guilib/GUIWindowManager.cpp` | 1439 | frame render entry |
| `system/shaders/GLES/2.0/` | 37 files | GUI and video GLSL ES 1.00 shaders |

### 2.3 KodiPS4

- `app/src/main.c` (Main): VideoOut and direct memory on 6.72.
- `app/src/stage_b.c` (Stage B): CPU VideoOut diagnostic on 6.72.
- `docs/16-ps4-graphics-research-and-mesa-build-findings.md`: stage history.

## 3. JellyFin-PS4 rendering architecture

JellyFin is a single-process, single-threaded UI renderer with worker threads
for artwork fetch and decode. The render loop is: process input, update state,
draw primitives into the canvas, then `present()`. [V]

```mermaid
flowchart TD
    A[App loop] --> B[buttons / scePadReadState]
    B --> C[Update UI state]
    C --> D[clear / rect / blend_rect / face_text]
    C --> E[draw_art / draw_art_smooth]
    D --> F[canvas: cached 1280x720 RGBA]
    E --> F
    F --> G[memcpy to VideoOut buffer]
    G --> H[sceVideoOutSubmitFlip]
    H --> I[wait flip equeue]
    I --> A
    subgraph Workers
      W1[HTTP fetch] --> W2[stb_image decode]
      W2 --> W3[scale_into / mips]
      W3 --> W4[art cache]
    end
    W4 --> E
```

Key properties:

- One canvas, `posix_memalign(64)` in ordinary cached memory
  (`platform_ps4.cpp:124`). The comment explains why: drawing into the
  write-combined display buffer made a simple boot frame take 13-16 ms of a
  16.7 ms budget. [V]
- Two display buffers in 8 MiB of direct memory (`platform_ps4.cpp:49-59`).
  Each 1280x720x4 buffer is 3,686,400 bytes; two fit in 8 MiB. [V]
- No GPU calls other than VideoOut. No shader, no texture object, no FBO. [V]
- 60 Hz target; `present()` waits for the flip event every frame, so the loop
  is paced by the display. [V]

## 4. Detailed framebuffer and VideoOut pipeline

### 4.1 Direct memory allocation

`platform_init()` (`platform_ps4.cpp:49`) does, in order:

1. Load the system-service module (`sceSysmoduleLoadModuleInternal`).
2. `sceUserServiceInitialize` and `sceUserServiceGetInitialUser`.
3. Storage init and crash diagnostics.
4. `scePadInit` and `scePadOpen(user, 0, 0, nullptr)`.
5. `sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, 0, 0, nullptr)`.
6. `sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), 8 MiB,
   0x200000, 3, &offset)` — 2 MiB alignment, type 3.
7. `sceKernelMapDirectMemory(&memory, 8 MiB, 0x33, 0, offset, 0x200000)`.
8. Two buffers: `buffers[0]=memory`, `buffers[1]=buffers[0]+WIDTH*HEIGHT`.
9. `sceVideoOutSetBufferAttribute(&attr, 0x80000000, 1, 0, WIDTH, HEIGHT,
   WIDTH)`.
10. `sceVideoOutRegisterBuffers(video, 0, buffers, 2, &attr)`.
11. `sceKernelCreateEqueue` and `sceVideoOutAddFlipEvent`.
12. `sceVideoOutSetFlipRate(video, 0)`.
13. `render_init()` (fonts).

[V] (`platform_ps4.cpp:49-70`)

### 4.2 Pixel format, size, stride, alignment

- Canvas and display pixels are 32-bit words, `0xAARRGGBB` in numeric value,
  which is bytes B,G,R,A in little-endian memory. `clear()` writes
  `0xff000000|color`; `rect()` does the same. [V] (`render.cpp:32-33`)
- Width 1280, height 720, stride = 1280 pixels (no padding). [V]
  (`platform.h:8`, `platform_ps4.cpp:61`)
- Direct memory alignment 2 MiB; canvas alignment 64 bytes. [V]
- Buffer attribute format `0x80000000`, tiling mode `1`, aspect ratio `0`.
  KodiPS4 Main uses the same format and tiling constants and is confirmed on
  firmware 6.72. [V] (`app/src/main.c:49-50`)

### 4.3 Drawing and presentation

- `framebuffer()` lazily allocates the canvas once and returns it; if
  allocation fails it falls back to the current display buffer. [V]
  (`platform_ps4.cpp:124-127`)
- `present()` copies the whole canvas to `buffers[frame_index]`, calls
  `sceVideoOutSubmitFlip(video, frame_index, 1, 0)`, then waits on the flip
  equeue while `sceVideoOutIsFlipPending(video) > 0`, then toggles
  `frame_index`. [V] (`platform_ps4.cpp:128`)
- The `1` flip argument is the flip mode. KodiPS4 uses
  `ORBIS_VIDEO_OUT_FLIP_VSYNC`; JellyFin's constant value matches that family.
  [I] The practical effect is one presented frame per display refresh, because
  the loop waits for the event before drawing the next frame. [V]
- Double buffering: `frame_index ^= 1` after each present. There is no triple
  buffer and no partial update. The full 3.5 MiB canvas is copied every frame.
  [V]

```mermaid
sequenceDiagram
    participant UI as UI loop
    participant C as Canvas (cached)
    participant B as VideoOut buffer
    participant V as sceVideoOut
    UI->>C: clear / draw primitives
    UI->>B: memcpy 1280x720x4
    UI->>V: SubmitFlip(index, mode=1)
    V-->>UI: flip event
    UI->>UI: frame_index ^= 1
```

### 4.4 Shutdown

`platform_shutdown()` waits up to 1 s for pending flips, unregisters buffers,
closes VideoOut, deletes the equeue, then unmaps and releases direct memory only
if VideoOut closed successfully. [V] (`platform_ps4.cpp:75-95`)

## 5. Text, image, blending, and UI rendering analysis

### 5.1 Text rasterization

- `render_init()` loads five TrueType/OpenType fonts with stb_truetype: Open
  Sans, Satoshi, Roboto Condensed Bold, Noto Sans JP, and Archivo Expanded
  ExtraBold. [V] (`render.cpp:17`)
- `glyph(cp, size, face)` clamps size to 8..64, caches glyph bitmaps in a
  `std::map` keyed by face/size/codepoint, frees all when the cache reaches
  4096 entries, and falls back to Noto Sans JP when the primary face lacks the
  codepoint. [V] (`render.cpp:18-25`)
- `face_text()` walks codepoints, blends each 8-bit glyph bitmap into the
  canvas with integer per-channel alpha, and advances by the glyph advance.
  It clips only by screen bounds and an optional max width. [V]
  (`render.cpp:36`)
- There is no HarfBuzz shaping, no bidi, no ligatures, and no kerning beyond
  the font's own advance. This is fine for Latin UI labels, not for Arabic or
  complex scripts. JellyFin handles complex scripts in subtitles elsewhere, not
  in this UI text path. [V]/[I]

### 5.2 Image decode, scale, composite

- Three worker threads fetch and decode artwork (`art.cpp:46`). Images are
  JPEG/PNG through stb_image, forced to RGBA, cached by key with LRU eviction
  at 64 entries. [V] (`art.cpp:22-62`)
- `scale_into()` (art.cpp:80) produces one scaled copy per requested size:
  - `cover=true` crops centered to fill; `cover=false` fits inside.
  - Shrinking uses box averaging over the source footprint to avoid shimmer.
  - It can mask to a circle.
  - Results are cached per size, at most three sizes per image.
- `draw_image()` (art.cpp:94) copies opaque rows directly; translucent rows use
  packed integer blending. [V]
- `draw_smooth()` (art.cpp:129) builds a mip chain once, picks the nearest level
  at least as large as the target, samples bilinearly in 8.8 fixed point, and
  covers edges fractionally for animation. [V]
- Animation uses float positions and `mono_us()` time; the UI never re-lays out
  through a GPU. [V]

### 5.3 Alpha blending

- `blend_rect()` (render.cpp:35) uses straight alpha with packed arithmetic:
  red and blue share one multiply, green another, `>>8` with an `a+1` bias.
- Glyph and image blending use the same integer approach.
- Alpha is straight (not premultiplied) in the canvas. [V]

### 5.4 UI composition and animation

- `ui_view.cpp` composes screens from primitives: `rect`, `blend_rect`,
  `round_rect`, `outline`, `circle`, `ring`, `draw_star`, `face_text`,
  `paragraph`, `fit_text`, `shimmer`, and artwork draws. [V]
  (`ui_view.cpp:16-100`)
- Layout is hard-coded for 1280x720 (constants such as `HOME_X0=64`,
  `HOME_TOP=96`, `HOME_CLIP=88`). There is no skin format, no scaling model,
  and no resolution-independent units. [V]
- Scrolling and focus animation are float easing in application state
  (`home_step`, `library_window`), not a retained animation system. [V]
- Input is polled: `buttons()` reads `scePadReadState`, filters the system
  "intercepted" bit, and returns a button mask. [V]
  (`platform_ps4.cpp:102-116`)

### 5.5 What this means for reuse

JellyFin's renderer is an immediate-mode 2D painter with a fixed resolution.
Kodi's GUI is a retained control tree that emits textured quads with arbitrary
texture coordinates, orientation, clipping rectangles, stencil masks, diffuse
modulation, and per-quad depth. The overlap is only the low-level idea of
"blend a source pixel over a destination pixel". [I]

## 6. Kodi GUI architecture findings

### 6.1 Render backend contract

`CRenderSystemBase` (`xbmc/rendering/RenderSystem.h:42`) is the platform render
contract. Pure virtual methods include:

- `InitRenderSystem`, `DestroyRenderSystem`, `ResetRenderSystem`
- `BeginRender`, `EndRender`, `PresentRender`
- `ClearBuffers`, `IsExtSupported`
- `SetViewPort`, `GetViewPort`
- `SetScissors`, `ResetScissors`
- `CaptureStateBlock`, `ApplyStateBlock`
- `SetCameraPosition`

[V] (`RenderSystem.h:54-120`)

There are two implementations upstream: `CRenderSystemGL` and
`CRenderSystemGLES`. `CRenderSystemGLES` also exposes a fixed set of GUI shader
methods (`ShaderMethodGLES`, 19 entries) and a `DrawGUIQuad` helper. [V]
(`xbmc/rendering/gles/RenderSystemGLES.h:93-208`)

### 6.2 Control render chain

```mermaid
flowchart TD
    A[CApplication frame] --> B[CGUIWindowManager::Render]
    B --> C[CGUIWindow::DoRender]
    C --> D[CGUIControlGroup::DoRender]
    D --> E[CGUIControl::DoRender per control]
    E --> F[CGUITexture / CGUILabel / CGUIImage ...]
    F --> G[CGUITexture::Begin / Draw / End]
    F --> H[CGUIFontTTF::Begin / DrawTextInternal / End]
    G --> I[CRenderSystemGLES or GL]
    H --> I
    I --> J[glDrawElements / glDrawArrays]
```

- `CGUIControl::DoRender()` at `GUIControl.cpp:197`.
- `CGUIWindow::DoRender()` at `GUIWindow.cpp:351`.
- `CGUIWindowManager::Render()` at `GUIWindowManager.cpp:1439`.

[V]

### 6.3 Textures

`CGUITexture` (`GUITexture.h:70`) is the retained texture node. It keeps
position, size, aspect, orientation, diffuse color, animation frames, and a
list of `Quad` segments. Rendering is split into:

- `Begin(color)`: bind texture and pick a shader.
- `Draw(x, y, z, texture, diffuse, orientation)`: emit vertices.
- `End()`: upload and draw.

[V] (`GUITexture.h:191-230`)

The GL implementation (`GUITextureGL.cpp`) uses `glGenBuffers`,
`glVertexAttribPointer`, `glDrawElements`, `glBlendFuncSeparate`, stencil tests,
and `glActiveTexture`. [V] (`GUITextureGL.cpp:44-200`)

Textures themselves are `CTexture` (`Texture.h:30`), which load image files
into CPU pixels (`CTextureBase::GetPixels`, `GetPitch` at
`TextureBase.h:52-60`) and then upload them to the GPU in `LoadToGPU()`. [V]
This is important: the CPU-side pixel data already exists before upload, so a
software backend can sample it directly. [I]

### 6.4 Fonts

`CGUIFontTTF` (`GUIFontTTF.h:85`) does layout with FreeType and HarfBuzz, caches
glyphs into a growing atlas texture, and keeps vertex buffers. The GL backend
(`GUIFontTTFGL.cpp:59`) creates the atlas with `glGenTextures`/`glTexImage2D`,
updates it with `glTexSubImage2D`, and draws with `glDrawElements`
(`GUIFontTTFGL.cpp:298`). [V]

The base class already has CPU-side glyph bitmaps and RGBA atlas pixels
(`m_texture`, `CopyCharToTexture`). A software backend can blit from those
pixels instead of uploading. [I]

### 6.5 Clipping, scaling, blending, stencil

- `CGraphicContext` (`GraphicContext.h`) owns viewport, scissor, resolution,
  overscan, UI scaling, and clip stack. `CGUIControl` pushes/pops clips through
  it. [V]
- Blending is straight alpha for GUI (`GL_SRC_ALPHA`,
  `GL_ONE_MINUS_SRC_ALPHA`), with a separate alpha equation for destination
  alpha. [V] (`GUITextureGL.cpp:88-98`)
- Stencil layers (`STENCIL_LAYER`) implement grouped masks. A software backend
  must emulate this with per-pixel masks or a scissor stack. [V]/[I]
- Rotation and orientation are encoded as texture coordinate permutations and
  vertex order, not as a transform matrix per quad. [V] (`GUITexture.h:210-220`)
- Kodi uses FBOs for GUI composition in some paths; a software backend must
  provide an offscreen surface abstraction or make those paths direct. [I]

### 6.6 Is there existing software rendering in Kodi?

A search for "software render" in `xbmc/rendering` and `xbmc/guilib` found
nothing. [V] The only CPU-side rendering infrastructure that exists is:

- `CDirtyRegion` tracking (which regions changed).
- CPU pixel storage in `CTexture`/`CTextureBase`.
- CPU glyph bitmaps in `CGUIFontTTF`.

There is no `CRenderSystemSoftware`, no software `CGUITexture`, and no software
`CGUIFontTTF`. A new backend must be written. [V]/[I]

### 6.7 Shaders and the GPU dependency

Kodi's GUI uses GLSL ES 1.00 files in `system/shaders/GLES/2.0/` (37 files).
`CShader::LoadSource()` inserts a `#define` prefix after `#version`, and the GL
backend compiles with `glCompileShader` at runtime. [V] See
`docs/04-graphics-audio-video.md` and `docs/10-shader-feasibility.md`.

A software backend removes the shader requirement for the GUI path only. It
does not solve video decode or video presentation. Those remain separate. [I]

### 6.8 Skin and feature preservation

Because the software backend implements the same `CGUITexture` and
`CGUIFontTTF` contracts, the skin engine, control tree, animations, and
localization stay unchanged. The parts that need work are the primitive
rasterizer, clipping/stencil, scaling filters, and the presentation layer. [I]

## 7. Reuse and integration possibilities

### 7.1 Potentially reusable components

These are small, self-contained ideas that could be reimplemented cleanly:

1. **Direct-memory + VideoOut setup sequence.** Allocate 2 MiB-aligned direct
   memory, register two buffers with `0x80000000`/tiling 1, add a flip event,
   and wait on the equeue. KodiPS4 already does this in `app/src/main.c`, so
   reuse the KodiPS4 code, not JellyFin's. [V]
2. **Cached canvas + single copy to the scanout buffer.** Draw into cached
   memory, then copy once. This avoids read-modify-write on write-combined
   memory. The comment in `platform_ps4.cpp:120-123` explains the measured
   reason. [V]
3. **Glyph bitmap cache** (keyed by face/size/codepoint, bounded, with a
   fallback face). Kodi already has a stronger version with HarfBuzz. Use as a
   pattern only. [V]
4. **Scaled-image cache with box averaging and mipmapped bilinear sampling.**
   Kodi has its own `TextureScaling` and mipmap code; JellyFin's version is a
   simple reference. [V]
5. **Packed integer alpha blending.** A known technique; reimplement if useful.

### 7.2 Architectural references only

- The overall loop shape: input -> state -> draw -> present -> wait.
- One canvas per frame and a full copy to scanout.
- Worker threads for image fetch/decode, never on the render thread.
- Artwork placeholders (shimmer) and fade-in.
- Screen composition as a sequence of primitives.

These are ideas, not code to copy. [I]

### 7.3 Unsuitable for direct reuse in Kodi

- **The drawing API.** `rect`/`blend_rect`/`face_text` cannot express Kodi's
  textured, rotated, clipped, stencil-masked quads with diffuse modulation. [V]
- **The font path.** No HarfBuzz shaping, no bidi, no complex scripts. Kodi
  needs all three. [V]
- **The fixed 1280x720 layout.** Kodi skins are resolution-independent and use
  a scaling model. JellyFin has hard-coded pixel constants. [V]
- **Application/UI coupling.** `ui_view.cpp` mixes layout, data, and drawing.
  Kodi separates controls, skin parsing, and rendering. [V]
- **The GPLv3 + NOTICE terms.** Copying code into Kodi changes Kodi's licence
  obligations. See section 11. [V]

### 7.4 Dependencies and coupling

JellyFin's renderer depends on:

- OpenOrbis headers: `orbis/VideoOut.h`, `orbis/Pad.h`,
  `orbis/UserService.h`, `orbis/libkernel.h`, `orbis/Sysmodule.h`,
  `orbis/SystemService.h`. [V] (`platform_ps4.cpp:6-11`)
- stb_truetype and stb_image (public domain / MIT). [V] (`render.cpp:6-12`,
  `art.cpp:12-16`)
- Fonts: Open Sans, Roboto Condensed (Apache 2.0), Satoshi (ITF), Noto Sans JP
  (OFL), Archivo (OFL). [V] (`NOTICE`)
- pthreads, C++ standard library. [V]

Coupling to JellyFin's app logic is high: drawing functions take JellyFin
`Item`, `Page`, `Theme`, `Settings`, and language objects. There is no clean
renderer interface. [V]

## 8. Comparison of the three integration strategies

### 8.1 Strategy A: adapt JellyFin's software renderer

**Feasibility:** Low for the GUI as a whole, medium for a few primitives. [I]

- Required changes: wrap the primitives, add clipping, add arbitrary textured
  quads, add orientation, add stencil, replace the font path, add scaling to
  Kodi's coordinate model.
- Complexity: high, because the result is effectively a new renderer with
  JellyFin code as a starting point.
- Performance: same CPU cost as Strategy B, plus adaptation overhead.
- Memory: same as Strategy B.
- Skin compatibility: poor unless the primitive set is greatly expanded.
- Maintenance: poor; two codebases with different design goals.
- Licensing: GPLv3 + NOTICE obligations enter KodiPS4.

**Verdict:** Not recommended for direct code reuse. [I]

### 8.2 Strategy B: Kodi-specific software renderer

**Feasibility:** Medium-high, with significant work. [I]

Implement new classes:

- `CRenderSystemSoftware : CRenderSystemBase`
- `CGUITextureSoftware : CGUITexture`
- `CGUIFontTTFSoftware : CGUIFontTTF`
- `CTextureSoftware : CTexture` (or use the base CPU pixels directly)
- `CWinSystemPS4 : CWinSystemBase` with a VideoOut presenter

Required changes: a new `xbmc/platform/ps4` tree, registration in
`CPlatform::InitStageOne()`, a CMake platform target, and the software
rasterizer.

- Complexity: high but bounded. The interfaces are small and stable.
- Performance: CPU-bound; depends on dirty regions and resolution.
- Memory: canvas + textures + glyph atlas.
- Skin compatibility: good, because the control tree and skin engine are
  unchanged.
- Maintenance: one backend in-tree.

**Verdict:** Viable, and the most direct way to preserve Kodi's GUI. [I]

### 8.3 Strategy C: intermediate CPU framebuffer abstraction

**Feasibility:** Medium-high; this is Strategy B with a cleaner boundary. [I]

Kodi renders into a CPU-accessible framebuffer through a thin render-system
abstraction. A separate PS4 presenter owns VideoOut and copies the framebuffer
to scanout. The renderer does not know about VideoOut; the presenter does not
know about Kodi controls.

```mermaid
flowchart LR
    A[Kodi GUI controls] --> B[CGUITexture / CGUIFontTTF software]
    B --> C[CRenderSystemSoftware]
    C --> D[CPU framebuffer\nRGBA 1280x720 or 1920x1080]
    D --> E[PS4 presenter]
    E --> F[sceVideoOutSubmitFlip]
```

- Required changes: same as B, plus a defined framebuffer interface.
- Complexity: high, but testable in layers: rasterizer on host, then PS4
  presenter, then integration.
- Performance: same as B; the copy is one extra full-frame pass.
- Memory: one canvas plus optional second canvas for double buffering.
- Skin compatibility: good.
- Maintenance: best separation; the presenter is small and replaceable.
- Dependencies: OpenOrbis only in the presenter.

**Verdict:** Recommended. It keeps the Kodi-specific work in Kodi and the
PS4-specific work in a small presenter. [I]

### 8.4 Summary table

| Criterion | A: adapt JellyFin | B: Kodi backend | C: intermediate FB |
|---|---|---|---|
| Feasibility | Low-medium | Medium-high | Medium-high |
| Source changes | Medium | High | High |
| Complexity | High | High | High but layered |
| Performance risk | High | High | High |
| Memory | Medium | Medium | Medium |
| Skin compatibility | Low | Good | Good |
| Maintenance | Poor | Good | Best |
| Licensing | GPLv3 + NOTICE | Clean | Clean |

## 9. Firmware 6.72 compatibility assessment

### 9.1 What JellyFin actually requires

README: firmware 13.52 or 14.00, GoldHEN. [V] That statement covers the whole
app, not only rendering. The app also uses networking, TLS, AvPlayer,
Videodec2, and system services that may need newer firmware. [V]/[I]

### 9.2 Rendering API availability on 6.72

The rendering subset JellyFin uses is:

- `sceVideoOutOpen`, `sceVideoOutSetBufferAttribute`,
  `sceVideoOutRegisterBuffers`, `sceVideoOutSubmitFlip`,
  `sceVideoOutIsFlipPending`, `sceVideoOutAddFlipEvent`,
  `sceVideoOutSetFlipRate`, `sceVideoOutUnregisterBuffers`,
  `sceVideoOutClose`. [V] (`platform_ps4.cpp:49-95`)
- `sceKernelAllocateDirectMemory`, `sceKernelMapDirectMemory`,
  `sceKernelMunmap`, `sceKernelReleaseDirectMemory`. [V]
- `sceKernelCreateEqueue`, `sceKernelWaitEqueue`, `sceKernelDeleteEqueue`. [V]
- `scePadInit`, `scePadOpen`, `scePadReadState`, `scePadClose`,
  `scePadSetLightBar`, `scePadResetLightBar`. [V]

KodiPS4 Main and Stage B already use the same VideoOut and direct-memory calls
on firmware 6.72 and report success. [V] (`app/src/main.c:115-175`,
`docs/16` section 3). KodiPS4 Main uses the same `0x80000000` format and tiling
1. [V] (`app/src/main.c:49-50`)

Therefore the **presentation path is very likely compatible with 6.72**. [I]
The CPU drawing code has no firmware dependency at all. [V]

### 9.3 What remains uncertain

- Whether `sceVideoOutSetFlipRate(video, 0)` behaves the same on 6.72. [H]
- Whether the flip event / equeue wait is reliable at 60 Hz on 6.72. [H]
- Whether 8 MiB of direct memory at 2 MiB alignment is always available. [H]
- Whether `scePadReadState` returns the same button mask and "intercepted" bit
  on 6.72. [H]
- Whether JellyFin's other subsystems (HTTP/TLS, AvPlayer, Videodec2) matter for
  a GUI-only port. They do not for rendering. [I]

### 9.4 Classification

| Item | Classification |
|---|---|
| CPU framebuffer drawing | Not firmware-dependent [V] |
| VideoOut buffer registration (format 0x80000000, tiling 1) | Actual PS4 tested on 6.72 by KodiPS4 Main [V] |
| `sceVideoOutSubmitFlip` + event wait | Actual PS4 tested on 6.72 by KodiPS4 Main/Stage B [V] |
| Direct memory alloc/map | Actual PS4 tested on 6.72 by KodiPS4 Main [V] |
| JellyFin's full app on 6.72 | Untested; README says 13.52/14.00 [U] |
| Flip pacing at 60 Hz | Hypothesis [H] |
| Pad mapping parity | Hypothesis [H] |

## 10. Performance and memory considerations

### 10.1 Memory

Measured from source constants (not measured on hardware):

- JellyFin canvas: 1280x720x4 = 3,686,400 bytes (3.5 MiB). [V]
- Two display buffers: 7,372,800 bytes (7.0 MiB), inside an 8 MiB direct
  memory block. [V]
- Total for presentation: about 10.5 MiB. [I]

For Kodi at 1920x1080:

- One canvas: 8,294,400 bytes (7.9 MiB).
- Two canvases (if double-buffered in CPU memory): 15.8 MiB.
- Two display buffers: 15.8 MiB.
- Textures and glyph atlas: depends on skin; Kodi commonly uses tens to a few
  hundred MiB. [I]

The 6.72 `gd` category is about 4.5 GiB and `gde` about 768 MiB (community
reports, see `docs/04`). A GUI-only app does not need Piglet, so `gd` is the
relevant category. [I]

### 10.2 CPU cost

- The JellyFin source comment says that drawing directly into the
  write-combined display buffer kept a simple boot frame at 13-16 ms of the
  16.7 ms budget, which is why the cached canvas was added. [V] (comment in
  `platform_ps4.cpp:120-123`)
- That is one app's UI at 1280x720, not Kodi's. [I]
- That is one app's UI, not Kodi's. Kodi can draw many more textured quads. [I]
- A full 1920x1080 redraw of a complex skin every frame is a real risk on the
  8-core Jaguar at 1.6 GHz. [H]
- Kodi's `CDirtyRegion` system can limit redraws to changed areas, which is the
  main mitigation. [V] (`xbmc/guilib/DirtyRegion.h`, used by `CGUIControl`)
- Target 1280x720 for the GUI first; treat 1080p as a later optimization. [I]

### 10.3 Scaling and filtering

- Nearest-neighbour scaling is cheap but looks poor on artwork.
- Bilinear scaling costs more; JellyFin precomputes scaled copies and mip
  levels to avoid per-frame resampling. [V] (`art.cpp:80-150`)
- Kodi has `TextureScaling` and mipmap support; a software backend should use
  the same precomputed-size strategy. [I]

### 10.4 Estimates (not measurements)

- Software GUI at 720p, simple skin: likely playable, unmeasured. [H]
- Software GUI at 1080p, complex skin: likely too slow without dirty regions,
  unmeasured. [H]
- Full-frame copy cost: memory bandwidth bound; 8 MiB per frame at 60 Hz is
  about 0.5 GB/s, which is small for the PS4 memory system. [I]

## 11. Licensing and attribution considerations

### 11.1 JellyFin-PS4 licence

- GPL-3.0-or-later (`LICENSE`). [V]
- `NOTICE` adds terms under GPLv3 section 7(b) and 7(c):
  1. Keep the NOTICE and copyright/licence notices intact.
  2. Credit "Based on JellyFin [PS] for PS4 by jw-notes" plus the URL, in the
     README/credits and in an About/Credits screen if the UI has one.
  3. Keep third-party credits for any of their work you keep.
  4. Do not present the material as your own original work; mark modified
     versions as changed, with the date.
  [V]

### 11.2 Kodi licence

- GPL-2.0-or-later (`LICENSE.md`, `LICENSES/`). [V]
- Because Kodi is "or-later", it can be distributed under GPLv3. Combining
  GPLv3 code with Kodi is therefore licence-compatible. [I]
- The NOTICE terms would then apply to the combined work: attribution in the
  About screen, NOTICE retention, and change marking. [I]

### 11.3 Scenarios

| Action | Obligations |
|---|---|
| Copy JellyFin source into Kodi | Kodi distributed under GPLv3; keep NOTICE; credit jw-notes in About; mark changes with date; keep third-party credits; provide source |
| Adapt algorithms, rewrite code | GPL applies only if the expression is copied; a clean reimplementation of ideas avoids copyright, but a legal review is advised. Attribution is still courteous. |
| Reimplement concepts independently | No JellyFin licence obligation for the code; still credit inspiration if desired. |
| Include third-party deps | Keep each dependency's licence: stb (public domain/MIT), FreeType (FTL/LGPL), HarfBuzz (MIT), fonts (Apache/OFL/ITF), etc. |

[I]

### 11.4 Recommendation

Do not copy JellyFin code into KodiPS4. Reimplement the small set of ideas
(cached canvas, VideoOut presenter, scaled-image cache) in KodiPS4's own style.
If any code is copied later, get a legal review and add the NOTICE obligations
to KodiPS4's About screen. [I]

## 12. Recommended implementation strategy

**Strategy C: an intermediate CPU framebuffer, implemented as a Kodi software
render system with a separate PS4 presenter.** [I]

Why:

1. It preserves Kodi's skin engine, control tree, animations, and localization.
2. It removes the GLSL/GPU dependency for the GUI, which is the largest blocker
   on retail firmware.
3. It keeps PS4-specific code small and replaceable.
4. It is testable in layers on a host before touching hardware.
5. It avoids GPLv3 code import and the associated NOTICE obligations.

Scope boundary: GUI only. Video decode, video presentation, and audio remain
separate. A software GUI does not make video playback work, and this report does
not claim otherwise. [I]

## 13. Proposed proof-of-concept milestones

These are proposals, not started work. Each milestone needs approval.

1. **M1: host rasterizer.** Implement `CRenderSystemSoftware` and a software
   `CGUITexture` on a desktop build; draw a static Kodi window to a PPM/PNG.
   Success: correct quads, clipping, alpha, and text at 1280x720.
2. **M2: font backend.** Implement `CGUIFontTTFSoftware` using the existing
   FreeType/HarfBuzz layout and CPU glyph atlas. Success: shaped Latin text and
   one RTL sample render correctly.
3. **M3: PS4 presenter.** Add `CWinSystemPS4` with direct memory, two VideoOut
   buffers, flip event, and a full-frame copy. Success: a test pattern presents
   at 60 Hz on 6.72.
4. **M4: Kodi GUI on PS4.** Connect M1-M3 to a minimal Kodi build; show the
   home window. Success: skin loads, navigation works, no crash.
5. **M5: performance pass.** Add dirty-region redraw and scaled-image cache;
   measure frame time at 720p. Success: stable interactive frame rate.
6. **M6: evidence review.** Record what works on 6.72 and what does not. Only
   then consider a Stage E.

Suggested first proof: M1 and M3 are independent and low risk; do them in
parallel. [I]

## 14. Outstanding questions and uncertainties

1. What is the real frame time of a typical Kodi skin drawn on the Jaguar CPU
   at 720p and 1080p? [U]
2. Can `CDirtyRegion` reduce redraw enough to keep 60 Hz? [U]
3. Does Kodi's GUI path require FBOs that a software backend must emulate? [U]
4. How many stencil-masked groups do common skins use, and what is the cheapest
   software emulation? [U]
5. Does `sceVideoOutSetFlipRate(0)` and the equeue wait behave the same on
   6.72 as on 13.52/14.00? [H]
6. Is 8 MiB of 2 MiB-aligned direct memory always available on 6.72? [H]
7. Does Kodi's texture pipeline keep CPU pixels for every texture, or free them
   after upload? If freed, the software backend must force retention. [U]
8. What is the memory cost of a full Kodi skin's textures and glyph atlas? [U]
9. Does Kodi's GUI depend on shader-based effects (blur, dither, HDR) that a
   software path cannot reproduce? [U]
10. Does the PS4 `gd` memory category leave enough headroom for Kodi plus
    textures? [U]

## 15. References

### 15.1 JellyFin-PS4

- Repository: `https://github.com/jw-notes/JellyFin-PS4`
- Commit: `97747882698f621115d4f9a66b3944dd5eed4482`
- `source/platform.h:8` — `WIDTH=1280, HEIGHT=720`
- `source/platform_ps4.cpp:49-70` — direct memory, VideoOut, buffers, flip event
- `source/platform_ps4.cpp:124-127` — cached canvas allocation
- `source/platform_ps4.cpp:128` — present, submit flip, wait, buffer swap
- `source/platform_ps4.cpp:75-95` — shutdown order
- `source/render.cpp:17` — font init
- `source/render.cpp:18-25` — glyph cache
- `source/render.cpp:32-36` — clear, rect, blend, text
- `source/art.cpp:46-62` — artwork workers and cache
- `source/art.cpp:80-92` — scale_into
- `source/art.cpp:94-127` — draw_image
- `source/art.cpp:129-150` — draw_smooth
- `source/ui_view.cpp:16-100` — UI primitives and composition
- `NOTICE`, `LICENSE` — GPLv3 and additional terms

### 15.2 Kodi

- Repository: `https://github.com/xbmc/xbmc`
- Commit: `d1c9a259827f557d09125be1ae1f6d0c8ca49902`
- `xbmc/rendering/RenderSystem.h:42` — `CRenderSystemBase`
- `xbmc/guilib/GUITexture.h:70` — `CGUITexture`
- `xbmc/guilib/GUITextureGL.cpp:24-156` — GL texture path
- `xbmc/guilib/GUIFontTTF.h:85` — `CGUIFontTTF`
- `xbmc/guilib/GUIFontTTFGL.cpp:59-298` — glyph atlas and draw
- `xbmc/guilib/Texture.h:30` — `CTexture`
- `xbmc/guilib/TextureBase.h:52-60` — `GetPixels`, `GetPitch`
- `xbmc/rendering/gles/RenderSystemGLES.h:93-208` — GLES backend
- `xbmc/windowing/GraphicContext.h` — clip and scaling
- `xbmc/windowing/WinSystem.h:60-160` — window system contract
- `xbmc/guilib/GUIControl.cpp:197` — `DoRender`
- `xbmc/guilib/GUIWindow.cpp:351` — window render
- `xbmc/guilib/GUIWindowManager.cpp:1439` — frame render entry
- `system/shaders/GLES/2.0/` — 37 GLSL ES 1.00 files

### 15.3 KodiPS4

- `app/src/main.c:49-50` — format `0x80000000`, tiling 1
- `app/src/main.c:115-175` — VideoOut open, register, flip on 6.72
- `app/src/stage_b.c` — CPU VideoOut diagnostic on 6.72
- `docs/04-graphics-audio-video.md` — graphics, shaders, memory categories
- `docs/10-shader-feasibility.md` — shader analysis
- `docs/16-ps4-graphics-research-and-mesa-build-findings.md` — stage history
