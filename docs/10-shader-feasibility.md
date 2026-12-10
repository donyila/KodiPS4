# 10. Shader feasibility: GLSL to a PS4 GPU program

Answer to Task 5 of the Phase 1 preparation. It answers three questions:

1. Can the source of OpenGNM, PS4GL_GNM and the OpenOrbis samples be reused?
2. What is the exact path from Kodi's GLSL to a PS4 shader binary?
3. What is still unproven?

**Method.** Source and documentation reading only. No build, no toolchain install, no console
test. Every claim below is marked **[verified]** (read in the upstream source or docs) or
**[reported]** (upstream author's claim, not reproduced by us) or **[unknown]**.

## 10.1 What the PS4 needs, and what Kodi gives

The PS4 GPU is GCN (GFX7 on the base model). A draw needs:

| PS4 needs | Where it comes from |
|---|---|
| Vertex and pixel shader programs in the `GnmVsShader` / `GnmPsShader` container (`GnmShaderFileHeader`, with a CRC32 and a non-standard index transform) | A compiler, or a precompiled binary |
| A shader input resource table: which user-data slots hold the vertex buffer table, the sampler table, the constant buffer table | Built by the renderer at bind time, must match the shader's declared usage |
| A fetch shader: a small GCN program that reads vertex attributes into VGPRs | opengnm's GCN assembler can generate it, or we write ours |
| Uniform values | Patched into user data (immediate constants) or a constant buffer |

Kodi gives us:

| Kodi gives | Fact |
|---|---|
| GLSL ES 1.00 source files | `system/shaders/GLES/2.0/`, **37 files**: 12 GUI vertex/fragment, 12 video/YUV, 13 post-process (tonemap, dither, gamma, hue-sat, convolution 4x4/6x6, gainmap, video filter, retroplayer) **[verified via GitHub API]** |
| Variant selection by `#define` prefix | `CShader::LoadSource(file, prefix)` inserts the prefix after the `#version` line; `InsertSource`/`AppendSource` splice helper files **[verified in `xbmc/guilib/Shader.cpp`]** |
| A compile step we can intercept | `CGLSLVertexShader::Compile()` and `CGLSLPixelShader::Compile()` call `glCreateShader`/`glShaderSource`/`glCompileShader`; `CGLSLShaderProgram::CompileAndLink()` calls `glCreateProgram`/`glAttachShader`/`glLinkProgram`; `Enable()` calls `glUseProgram` and `glValidateProgram` **[verified]** |
| Uniform names that must survive translation | `m_samp0`, `m_samp1`, `m_unicol`, `m_cord0`, `m_cord1`, `m_proj`, `m_modelview`, `m_sdrPeak`, and the video matrix/tonemap uniforms **[verified in the shader files]** |

So the problem is: **37 files × a bounded set of define prefixes → PS4 shader binaries, plus a
bridge that maps Kodi's GL shader objects and uniforms onto GNM.**

## 10.2 Can we reuse the existing projects?

| Project | License | What can be reused | What cannot | Evidence |
|---|---|---|---|---|
| **opengnm** | MIT | The `sceGnm*` API layer: command buffers, render targets, GNF textures, shader binary parsing and binding, surface/`gpuaddr` computation, GCN assembler for fetch shaders, the draw/submit path. It builds with OpenOrbis. | It is not a renderer: no GL, no state cache, no Kodi draw model. On retail, 122 of 207 functions are stubs. Init register sequences are firmware-specific. | README + `OPENGNM_REWRITE_PLAN.md` **[verified]**. Hardware validation on FW 9.00 **[reported]** |
| **opengnm-psbc** | MIT | The whole SPIR-V → PS4 shader binary back end, as a library (`libpsbc`), plus the CLI. It cross-compiles to `libpsbc.orbis.a` (477 objects) with OpenOrbis, and `vulkan-ps4` uses it for **runtime** compilation on the console. Vendored Mesa 26.2.0 NIR + ACO. | The GLSL front end: `psbc` takes **SPIR-V**, not GLSL. Targets PS5 first; GFX7 is "compatibility". Validated with one VS+PS triangle. | README **[verified]**; triangle on FW 9.00 GFX7 **[reported]** |
| **vulkan-ps4** | MIT | Nothing directly. It is an ICD, and Kodi has no Vulkan renderer. | Not pluggable into `CRenderSystemBase` | README **[verified]** |
| **PS4GL_GNM** | MIT | Design reading: how a small GLES-style state machine was laid over GNM, and its host-side LLVM-based GLSL → GCN tool. | Its compiler is a host tool on LLVM, not a library we can link; the project is 7 commits old and its demo is on a PS4 Pro. | README **[verified]** |
| **OpenOrbis samples** | GPL-3.0 (tools) | `hello_world` for the build/package flow, `graphics` for `libSceVideoOut` + flip, `audio-wav` for AudioOut, `net_*` for sockets, `_common/graphics.h` for the VideoOut sequence. | The `graphics` sample is **CPU rendering** into a VideoOut buffer. It contains no GNM code and no shader. It is not evidence that GPU drawing works. | `samples/graphics/graphics/main.cpp` **[verified]** |

**Bottom line.** The reusable pieces are the GNM API layer (opengnm) and the shader back end
(opengnm-psbc). The missing pieces are the **GLSL front end** and the **GL subset renderer**.
Both are ours to write or to link (glslang for the front end).

## 10.3 The exact path, step by step

### Step 0 — dump the real shader set (do this first, on a PC)

A debug build of Kodi on Linux with a one-line patch to `CShader::Compile()` logs the final
`m_source` of every program it compiles. Exercise the GUI (Estuary home, video info, OSD,
subtitles) and one video of each format (8-bit 4:2:0, 10-bit, HDR). Result: a finite list of
(source string, hash) pairs, plus the define prefixes actually used.

This replaces Phase 0's assumption that the set cannot be enumerated. It can, but only by
running Kodi. **Do not guess the list from the source.**

### Step 1 — GLSL → SPIR-V

Use `glslang` as a library or as `glslangValidator` on the host:

```
glslangValidator -V --client opengl100 -S vert gles_shader.vert -o shader.vert.spv
```

Points to watch: the sources are **ESSL 1.00** (`#version 100`, `precision mediump float`,
`varying`, `texture2D`, `gl_FragColor`). glslang accepts ESSL 100 and emits SPIR-V with
`RelaxedPrecision` decorations. `mediump` has no GCN equivalent; ACO treats it as 32-bit float.
That is acceptable for Kodi's use (colours and matrices), but it must be checked on the
tonemap and convolution shaders where precision shows.

### Step 2 — SPIR-V → PS4 shader binary

```
opengnm-psbc -s vertex   -f shader.vert.spv -o shader.vert.sb -4
opengnm-psbc -s fragment -f shader.frag.spv -o shader.frag.sb -4
```

`-4` selects PS4 base (GFX7). The output is a `GnmShaderFileHeader` container with the CRC32
and index transform that `sceGnmSetVsShader` / `sceGnmSetPsShader` expect. `tests/verify_sb.py`
checks the container for all 8 stages on the host.

Cost to expect: `libpsbc` is a 477-object static library built from Mesa. Expect a large
`eboot.bin` addition if linked into the app, and a compile time per shader that must be
measured (ACO is fast on a PC, unmeasured on a 1.6 GHz Jaguar core).

### Step 3 — package the binaries

Two designs, both keep the GLSL as the "preferred form" for the GPL (see
[06](06-licensing.md) §6.7):

**A. Build-time cache.** A build script walks the Step 0 list, runs Steps 1–2, and writes:

```
system/shaders/PS4/index.txt      # <sha256 of assembled source> <stage> <file.sb>
system/shaders/PS4/<hash>.vert.sb
system/shaders/PS4/<hash>.frag.sb
```

At runtime the shim hashes the assembled source text (after the prefix is inserted, exactly
as `CShader` built it) and looks up the binary. Unknown hash → log and fail that program
visibly, never silently.

**B. Runtime compile.** Link `glslang` + `libpsbc` into `eboot.bin`. On an unknown program,
compile on the console and cache the result in `/data/kodi/shader-cache/<hash>.sb`. Removes
the enumeration risk; costs binary size, memory and startup time.

Recommended: **A first, B as the fallback for unknown variants.** A is deterministic and
keeps the console binary small; B covers shaders we did not see in Step 0. A and B share the
same hash key, so they compose.

### Step 4 — bind at draw time

The renderer must, for each program:

1. Build the shader resource table: sampler slots for `m_samp0`/`m_samp1`, a constant buffer
   or immediate constants for the matrices and colour uniforms.
2. Generate the fetch shader from the vertex attribute layout that Kodi's GUIL uses
   (`pos`, `col`, `tex`), with opengnm's GCN assembler.
3. Patch uniforms per draw. Kodi uses individual `glUniform*` calls, so the shim must keep a
   shadow copy and write it into the constant buffer or user data at bind time.
4. Call `sceGnmSetVsShader` / `sceGnmSetPsShader` with the pointer descriptors and the
   matching `GnmShaderInputUsage` table.

This is the part that the opengnm triangle does **not** exercise: the triangle has one
constant buffer and no samplers. Kodi has two samplers and a dozen uniforms per program.

### Step 5 — intercept in Kodi

Kodi calls GL directly, so the interception point is the GL entry points, not `CShader`:

- New files only: `xbmc/rendering/ps4/` provides `glCreateShader`, `glShaderSource`,
  `glCompileShader`, `glCreateProgram`, `glAttachShader`, `glLinkProgram`, `glUseProgram`,
  `glValidateProgram`, `glGetUniformLocation`, `glUniform*`, `glGetShaderiv` and the error
  log calls.
- `CShader` is untouched. The assembled source string arrives in `glShaderSource`, which is
  exactly the string we hash. No patch to Kodi's shader code is needed.
- `glValidateProgram` can return success; `glGetShaderInfoLog` must return our diagnostic text
  so a failed lookup appears in `kodi.log`.

A small `TARGET_PS4` patch to `CShader` remains an option if the GL shim proves awkward, but it
is not required by design.

## 10.4 What GLSL ES 1.00 features the path must survive

Checked against the 37 files:

| Feature | Present | Risk |
|---|---|---|
| `precision mediump/lowp` | Yes, every file | Low: glslang accepts, ACO ignores |
| `varying`, `attribute`, `gl_FragColor`, `texture2D` | Yes | Low: glslang lowers them to SPIR-V locations |
| Constant-bound `for` loops | Yes (`gles_convolution-4x4/6x6.frag`) | Medium: unrolled or not by ACO; check code size and VGPR pressure |
| `if` on uniforms | Yes (limited range, tone map) | Low |
| Multiple samplers in one program | Yes (`m_samp0`, `m_samp1`) | Medium: sampler table layout |
| Preprocessor `#if defined(...)` with our prefix | Yes | None: resolved before glslang |
| No integer arithmetic, no arrays indexed by uniforms | — | Not an issue |

## 10.5 What is still unproven

1. **FW 6.72.** Every opengnm/psbc hardware report is FW 9.00. Our console is 6.72. Phase 1
   `t_gnm` tests one `psbc` shader pair before any Kodi work.
2. **ACO output quality on GFX7 for 37 real shaders.** One triangle is not a corpus.
3. **Uniform and sampler binding.** Kodi's per-draw uniform patching is not exercised by any
   sample.
4. **Fetch shader for Kodi's attribute layout.** opengnm can generate fetch shaders; nobody
   has shown one for Kodi's `pos/col/tex` layout.
5. **Runtime compile cost and binary size** if design B is used.
6. **The GL subset.** It is not a shader problem, but it decides the schedule. Phase 4 week 1
   must size it with a real Estuary frame.

## 10.6 Verification plan (feeds Phase 4)

| Step | Test | Pass condition |
|---|---|---|
| 1 | `t_gnm` on 6.72: one `psbc -4` VS+PS triangle | Pixels correct, 600 frames, no GPU hang |
| 2 | Host: compile all 37 files with the prefixes from Step 0 | 100 % compile, `verify_sb.py` passes |
| 3 | Console: load 5 representative programs (GUI default, GUI font, YUV 8-bit, tonemap, convolution) | No firmware reject, no CRC error |
| 4 | Console: draw the Estuary home screen with design A | Correct image, 60 fps static |
| 5 | Console: play one 8-bit file and one 10-bit file | Correct colours, no shader fallback in `kodi.log` |
| 6 | Unknown-shader path | Design B compiles and caches, or the log names the missing hash |

If step 1 fails, the project stops at Phase 4 and this document is the record.

## Sources

- <https://github.com/PS4-OpenGNM/opengnm>
- <https://github.com/PS4-OpenGNM/opengnm-psbc>
- <https://github.com/PS4-OpenGNM/opengnm-stack/blob/main/docs/architecture.md>
- <https://github.com/PS4-OpenGNM/vulkan-ps4>
- <https://github.com/markabrazuk336-maker/PS4GL_GNM>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/tree/master/samples>
- <https://github.com/xbmc/xbmc/blob/master/xbmc/guilib/Shader.cpp>
- <https://github.com/xbmc/xbmc/tree/master/system/shaders/GLES/2.0>
- <https://github.com/KhronosGroup/glslang>
