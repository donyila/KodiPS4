# 10. Shader feasibility: GLSL to a PS4 GPU program

Answer to Task 5 of the Phase 1 preparation, corrected after a real host test on
2026-12-10. It answers four questions:

1. Can the source of OpenGNM, PS4GL_GNM and the OpenOrbis samples be reused?
2. Can Kodi's GLSL ES 1.00 shaders be turned into SPIR-V at all?
3. What is the exact path from Kodi's GLSL to a PS4 shader binary?
4. What is still unproven?

**Method.** Source reading, plus a host-only test with real Kodi shader files and a real
`glslang` release. No console test. Claims are marked:

- **[tested]** — reproduced on the host, with the command and the output in this document.
- **[verified]** — read in the upstream source or documentation.
- **[reported]** — upstream author's claim, not reproduced by us.
- **[unknown]** — no evidence either way.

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
| GLSL ES 1.00 source files | `system/shaders/GLES/2.0/`, **37 files**: 32 complete shaders and 5 include-only fragments **[verified via the GitHub API]** |
| Variant selection by `#define` prefix | `CShader::LoadSource(file, prefix)` inserts the prefix after the `#version` line; `InsertSource`/`AppendSource` splice helper files **[verified in `xbmc/guilib/Shader.cpp`]** |
| A compile step we can intercept | `CGLSLVertexShader::Compile()` and `CGLSLPixelShader::Compile()` call `glCreateShader`/`glShaderSource`/`glCompileShader`; `CGLSLShaderProgram::CompileAndLink()` calls `glCreateProgram`/`glAttachShader`/`glLinkProgram`; `Enable()` calls `glUseProgram` and `glValidateProgram` **[verified]** |
| Uniform names that must survive translation | `m_samp0`, `m_samp1`, `m_unicol`, `m_cord0`, `m_cord1`, `m_proj`, `m_modelview`, `m_sdrPeak`, `m_sampY`, `m_sampU`, `m_sampV`, `m_yuvmat` and others **[verified in the shader files, and shown to survive into SPIR-V in 10.4]** |

## 10.2 Can we reuse the existing projects?

| Project | License | What can be reused | What cannot | Evidence |
|---|---|---|---|---|
| **opengnm** | MIT | The `sceGnm*` API layer: command buffers, render targets, GNF textures, shader binary parsing and binding, surface/`gpuaddr` computation, GCN assembler for fetch shaders, the draw/submit path. It builds with OpenOrbis. | It is not a renderer: no GL, no state cache, no Kodi draw model. On retail, 122 of 207 functions are stubs. Init register sequences are firmware-specific. | README + `OPENGNM_REWRITE_PLAN.md` **[verified]**. Hardware validation on FW 9.00 **[reported]** |
| **opengnm-psbc** | MIT | The intended SPIR-V → PS4 shader binary back end, as a library (`libpsbc`), plus a CLI. Cross-compiles to `libpsbc.orbis.a` with OpenOrbis; `vulkan-ps4` uses it for runtime compilation. Vendored Mesa 26.2.0 NIR + ACO. | The GLSL front end: `psbc` takes **SPIR-V**, not GLSL. **Its host build does not work at commit `28697f0` (see 10.6).** Targets PS5 first; GFX7 is "compatibility". | README **[verified]**; triangle on FW 9.00 GFX7 **[reported]**; host build failure **[tested]** |
| **vulkan-ps4** | MIT | Nothing directly. It is an ICD, and Kodi has no Vulkan renderer. | Not pluggable into `CRenderSystemBase` | README **[verified]** |
| **PS4GL_GNM** | MIT | Design reading: how a small GLES-style state machine was laid over GNM, and its host-side LLVM-based GLSL → GCN tool. | Its compiler is a host tool on LLVM, not a library we can link; the project is 7 commits old and its demo is on a PS4 Pro. | README **[verified]** |
| **OpenOrbis samples** | GPL-3.0 (tools) | `hello_world` for the build/package flow, `graphics` for `libSceVideoOut` + flip, `audio-wav` for AudioOut, `net_*` for sockets, `_common/graphics.h` for the VideoOut sequence. | The `graphics` sample is **CPU rendering** into a VideoOut buffer. It contains no GNM code and no shader. It is not evidence that GPU drawing works. | `samples/graphics/graphics/main.cpp` **[verified]** |

**Bottom line.** The reusable pieces are the GNM API layer (opengnm) and, in principle, the
shader back end (opengnm-psbc). The missing pieces are a **working GLSL front end** (glslang
plus a source transform) and the **GL subset renderer**. The front end is now partly proven;
the back end is not.

## 10.3 The GLSL ES 1.00 problem — tested

Phase 0 of this review said to run `glslangValidator -V -S vert` on Kodi's shaders. **That does
not work.** Tested with the official glslang 16.7.0 Linux release:

```
$ glslangValidator -V -S vert gles_shader.vert -o out.spv
ERROR: #version: ES shaders for SPIR-V require version 310 or higher
ERROR: gles_shader.vert:21: '#version' : must occur first in shader
ERROR: 5 compilation errors.  No code generated.
```

The version line is line 21 because every Kodi shader begins with a 20-line GPL comment block.
glslang enforces two rules that Kodi's files break:

1. **SPIR-V output needs GLSL ES 310 or newer.** `#version 100` is rejected. This is correct
   per the Vulkan/OpenGL SPIR-V environment spec, which has no ES 1.00 profile.
2. **In the ES profile the `#version` directive must be the first token.** A copyright comment
   before it is an error ("statement must appear first in es-profile shader; before comments").

So a **source transform is mandatory**. There is no flag that makes glslang accept ES 1.00.

### The transform, and what it must change

| ES 1.00 | ES 3.10 | Needed | Note |
|---|---|---|---|
| `#version 100` | `#version 310 es`, **first line of the file** | Yes | Must move above the license comment |
| `attribute` (vertex) | `in` | Yes | |
| `varying` (vertex) | `out` | Yes | |
| `varying` (fragment) | `in` | Yes | |
| `gl_FragColor` | a declared `out mediump vec4 fragColor;` | Yes | The explicit `mediump` matters: a declaration before a default-precision statement is an error, and in `gles_gainmap.frag` the precision statement sits inside `#ifdef GL_FRAGMENT_PRECISION_HIGH`, so plain `out vec4` fails |
| `texture2D(`, `texture2DProj(`, `textureCube(` | `texture(`, `textureProj(` | Yes | Renamed in ES 3.00 |
| `precision mediump float;` | unchanged | No | Still valid, still required in fragment shaders |
| `lowp` / `mediump` on varyings | unchanged | No | Valid on `in`/`out` in ES 3.10 |
| Interface locations | none | Depends | Kodi binds by name. glslang needs `--auto-map-locations` for the OpenGL target; locations are then arbitrary but stable per compile |

Two transform traps found by testing and fixed in the script:

1. The output declaration must not be inserted after the last `precision` line. In
   `gles_gainmap.frag` that line is inside an `#ifdef`, so the declaration ended up inside the
   block and disappeared when the block was false.
2. Kodi's `InsertSource("gles_dither_body.frag", "gl_FragColor")` anchor becomes ambiguous
   after the transform: `fragColor` now appears in the new output declaration too. The content
   must be inserted at the **assignment**, not at the first match.

### The `-V` versus `-G` problem — tested

The host test now has a separate probe group for this question. Each file is compiled with both
flavours and the expected exit code is part of the check:

| Probe file | `-V` (Vulkan) | `-G` (OpenGL) | Why |
|---|---|---|---|
| `quad.vert` (attributes only) | pass, 820 B | pass, 952 B | Valid in both flavours |
| `tri.vert` (`gl_VertexIndex`) | pass, 1136 B | **fail**: `'gl_VertexIndex' : undeclared identifier` | `gl_VertexIndex` is Vulkan-only |
| `tri.frag` (fixed colour) | pass, 380 B | pass, 380 B | No uniforms |
| `uniform.vert` (`mat4`, `float`) | **fail**: `non-opaque uniforms outside a block` | pass, 1204 B | Plain uniforms are legal only in the OpenGL flavour |
| `uniform.frag` (`sampler2D`, `vec4`) | **fail**: same error | pass, 688 B | Same rule |

So a Vulkan-flavour triangle test says **nothing** about Kodi's shaders: it compiles because it
has no plain uniforms. A Vulkan triangle is still a valid test of the PS4 back end (it is the
smallest input), but it must not be read as "Kodi shaders will compile".

Kodi uses plain uniforms (`uniform sampler2D m_samp0;`, `uniform mat4 m_matrix;`). Vulkan
flavour SPIR-V does not allow that:

```
$ glslangValidator -V -S vert --auto-map-locations --auto-map-bindings gles_shader.vert.310.vert
ERROR: 'non-opaque uniforms outside a block' : not allowed when using GLSL for Vulkan
```

OpenGL flavour SPIR-V does allow it, and it compiles:

```
$ glslangValidator -G -S vert --auto-map-locations gles_shader.vert.310.vert -o v.spv   # exit 0
$ glslangValidator -G -S frag --auto-map-locations gles_shader_default.frag.310.frag -o f.spv  # exit 0
```

Consequences:

- The pipeline must use **`-G` (OpenGL SPIR-V)**. Wrapping every uniform in a block is the
  alternative, but that breaks Kodi's `glGetUniformLocation(name)` model, so it is rejected.
- Whether **psbc accepts OpenGL-flavour SPIR-V** is **[unknown]**. Its own test suite feeds
  Vulkan-flavour SPIR-V from `glslangValidator -V`. This is the first question for the back end.

## 10.4 Test results — 37 real Kodi shader files

Tooling, exact versions:

| Item | Value |
|---|---|
| Kodi shader source | `xbmc/xbmc`, `system/shaders/GLES/2.0/`, 37 files, pinned to commit **`9c3d30538c7d4585b8431cad0df0fac1f457a17a`** (committed 2026-12-10T14:34:43Z) |
| glslang | 16.7.0 official Linux release, `glslangValidator` 11:16.7.0, SPIR-V 1.6 generator |
| Command | `glslangValidator -G -S <stage> --auto-map-locations <file> -o <out>.spv` |
| Host | Linux x86_64 cloud sandbox, no console involved |

### Per-file result

| Result | Count | Detail |
|---|---|---|
| Compiles to SPIR-V after the transform | **30** | 12 vertex, 18 fragment |
| Include-only fragment (no `#version`, spliced into another file) | 5 | `gles_dither_body.frag`, `gles_dither_uniforms.frag`, `gles_gamma.frag`, `gles_huesat.frag`, `gles_tonemap.frag` |
| Fails | **2** | `gles_shader_rgba_oes.frag`, `gles_shader_rgba_bob_oes.frag` |

The two failures are expected and not a problem for PS4:

```
ERROR: 'samplerExternalOES' : required extension not requested: GL_OES_EGL_image_external_essl3
```

`samplerExternalOES` is the Android external-texture type. Orbis has no such texture, and the
port will not register those formats, so those two programs are simply not built.

### Composed video shader, with real Kodi defines

Kodi builds the video fragment shader by loading `gles_yuv2rgb_basic.frag` and inserting
`gles_tonemap.frag`, `gles_dither_uniforms.frag` and `gles_dither_body.frag`. That composition
was reproduced on the transformed sources, then compiled with real define prefixes:

| Defines | Result | SPIR-V size |
|---|---|---|
| `-DXBMC_YV12` | pass | 2504 B |
| `-DXBMC_NV12` | pass | 2504 B |
| `-DXBMC_YV12 -DKODI_LIMITED_RANGE` | pass | 2504 B |
| `-DXBMC_NV12 -DXBMC_DITHER -DKODI_TONE_MAPPING_HABLE` | pass | 3924 B |
| `-DXBMC_NV12 -DXBMC_DITHER -DKODI_TRANSFER_PQ` | pass | 3784 B |

All 31 produced modules start with the SPIR-V magic `0x07230203`, version 1.0.

### Reproducing a previous run

The runner resolves `KODI_REF` (a branch, a tag or a SHA) to a full 40-character commit SHA
with the GitHub API, records the SHA in `results.txt`, and downloads every shader from that
SHA. A run is reproduced with `KODI_REF=<recorded SHA> ./run.sh`. The dates and sizes in this
section are from the run at `9c3d30538c7d…`.

### Uniform and varying names survive

`strings` on the SPIR-V shows the Kodi names are kept as `OpName`:

```
m_sampY m_sampU m_sampV m_yuvmat m_coefsDst m_primMat m_luminance m_toneP1
m_dither m_ditherEnabled m_ditherquant m_dithersize m_alpha m_step
```

And for the GUI program: `m_unicol`, `m_sdrPeak`, `fragColor`. So a name → binding table is
possible without changing Kodi.

### What the test does not show

- It does not run on a PS4. No GPU program was produced, loaded, or drawn.
- It does not feed the SPIR-V to `psbc` (see 10.6).
- It does not prove the SPIR-V is accepted by any driver. glslang produced it; no separate
  `spirv-val` run was made, and that tool is not in the release archive.

## 10.5 The exact path, revised

### Step 0 — collect the real variant set (not just the 37 files)

**Finding 37 files is not the same as enumerating the runtime variants.** Each program is a
file plus a `#define` prefix plus inserted fragments, and the prefix depends on pixel format,
colour primaries, transfer function, tone map method, dithering and bit depth. The count of
reachable combinations is not known.

How to collect them:

1. Build Kodi on Linux with one logging line in `CShader::Compile()` (or in `glShaderSource`)
   that writes the final source of every program to a file, named by SHA-256.
2. Exercise a fixed script: start, home screen, settings, video info, OSD, subtitles, one 8-bit
   SDR file, one 10-bit SDR file, one HDR file, one interlaced file.
3. Keep the resulting corpus as the input list. It is finite because Kodi's renderer
   constructs it from a fixed set of flags, but the list must be observed, not guessed.

Missing variants, if runtime compilation is not available (design A only):

- The shader shim hashes the assembled source. On a miss it must **fail the program and log the
  hash plus the source**, never substitute an approximate shader.
- Kodi then shows a black or missing element rather than a wrong image, and the log gives the
  exact file to add to the cache.
- A miss is a build-pipeline bug, not a runtime feature. The report format makes it fixable
  without a console debugger.
- Design B (runtime compile) removes the class of problem entirely, at the cost of binary size
  and compile time on the console. Keep it as the fallback.

### Step 1 — transform

Apply the rules in 10.3. Keep the transform in the build, not in a patched Kodi: the shim
receives the assembled source in `glShaderSource`, transforms it, and hashes the **original**
Kodi text so the cache key is stable across transform changes... (the transform is part of the
key only if the cache is built by the same tool version; record the tool version in the index).

### Step 2 — GLSL → SPIR-V

```
glslangValidator -G -S vert   --auto-map-locations in.vert -o out.vert.spv
glslangValidator -G -S frag   --auto-map-locations in.frag -o out.frag.spv
```

`-G` because of 10.3. `--auto-map-locations` because Kodi has no layout qualifiers.

### Step 3 — SPIR-V → PS4 shader binary

```
opengnm-psbc -s vertex   -f out.vert.spv -o out.vert.sb -4
opengnm-psbc -s fragment -f out.frag.spv -o out.frag.sb -4
```

**This step is not demonstrated.** See 10.6.

### Step 4 — package

**A. Build-time cache.** `system/shaders/PS4/index.txt` maps
`<sha256 of assembled Kodi source> <stage> <file.sb>`, plus `build-shaders.sh` and the
transform script. Unknown hash → visible failure.

**B. Runtime compile.** Link glslang + `libpsbc` into `eboot.bin`, compile on the console,
cache under `/data/kodi/shader-cache/`.

A then B is still the recommendation, but only after step 3 works at all.

### Step 5 — bind at draw time

Unchanged from the first version: shader resource table, fetch shader from the GUI attribute
layout, per-draw uniform patching, `sceGnmSetVsShader` / `sceGnmSetPsShader`. Names are
available from SPIR-V, which makes the uniform map possible.

### Step 6 — intercept in Kodi

Unchanged: implement the GL entry points in `xbmc/rendering/ps4/`; `CShader` stays untouched.

## 10.6 `opengnm-psbc` could not be built — tested

The README says `make` builds the CLI and `libpsbc.a`. At commit
`28697f0` (`git rev-parse HEAD`, 2026-12-10) it does not. Exact sequence:

| Step | Result |
|---|---|
| `git clone --depth 1 …/opengnm-psbc` | 39 MiB, ok |
| `make` | fails: `Makefile:14: config.mak: No such file or directory` — `config.mak` is in the plan document but not in the repository |
| with a hand-written host `config.mak` | fails: `util/format/u_format_gen.h: No such file or directory` — not generated by the Makefile and not in the tree |
| after generating it with `u_format_table.py --enums` | fails: `u_format_pack.h` missing (same cause) |
| after generating `u_format_pack.h` and `u_format_table.c` | fails: `builtin_types.h` missing (generated by `builtin_types_h.py`, which needs `--out`) |
| after that | fails: `pthread_barrier_t` unknown — `_XOPEN_SOURCE=500` hides it; needs `_GNU_SOURCE` |
| after that | fails: `util/shader_stats.h` and `vk_struct_type_cast.h` missing; only `shader_stats.rnc`/`.xml` are vendored |

A second attempt on 2026-12-10, starting from the existing clone (with the hand-written
`config.mak`) and a single job, stops at the first file it compiles:

```
libpsbc/psbc_compile.c:23:10: fatal error: util/shader_stats.h: No such file or directory
make: *** [Makefile:288: libpsbc/psbc_compile.o] Error 1
```

Other objects fail on `glsl_type_builtin_error` (undeclared) and on missing headers.

Result: **2 of 477 objects built, no `libpsbc.a`, no `opengnm-psbc` binary.** The vendored Mesa
tree is incomplete for a host build. The PS4 path (`make -f Makefile.orbis`) was not tried; it
needs the OpenOrbis toolchain, which this review is not allowed to install.

**Consequence for the project:** the SPIR-V → PS4 shader binary step has **no verified tool**
right now. It is either fixed upstream (missing files committed or generated) or worked around
(build the same Mesa NIR/ACO libraries ourselves). Until then, the shader path stops after
SPIR-V.

## 10.7 What is still unproven

| # | Unknown | How it gets settled |
|---|---|---|
| 1 | Whether `psbc` accepts **OpenGL-flavour** SPIR-V | Host test as soon as the tool builds; the runner now reports per-flavour counts |
| 2 | Whether the PS4 firmware accepts `psbc` output on **6.72** | `t_gnm` on the console |
| 3 | ACO output quality for all 30 real shaders on GFX7 | Host compile of the whole corpus, then visual check on console |
| 4 | The real runtime variant count and the define set | Step 0 instrumented Kodi build |
| 5 | Uniform and sampler binding for Kodi's per-draw patching | Phase 4 spike |
| 6 | Fetch shader for Kodi's `pos/col/tex` attribute layout | Phase 4 |
| 7 | Runtime compile cost and binary size (design B) | Measured after step 3 works |
| 8 | The GL subset (buffers, FBOs, state, `glReadPixels`) | Phase 4 week 1 |

## 10.8 Feasibility rating

| Question | Before this review | Now | Reason |
|---|---|---|---|
| Can Kodi's GLSL be turned into SPIR-V? | Assumed yes with one command | **Yes, with a transform** — 30/32 complete files, 5/5 composed variants **[tested]** | 10.4 |
| Can SPIR-V become a PS4 shader binary? | Assumed yes | **Unproven** — the compiler does not build at its current commit **[tested]** | 10.6 |
| Does `psbc` accept the OpenGL flavour that Kodi's uniforms need? | Not asked | **Unproven** — no binary to test with; the test records the per-flavour result when one exists | 10.3, 10.6 |
| Is the shader path as a whole proven? | Rated "medium risk" | **Still unproven.** The front half is now measured; the back half is blocked | — |

The graphics work is therefore **not** de-risked yet. The earlier statement that "the shader
problem is smaller than Phase 0 said" is only true for the front end. The overall Phase 4
go/no-go gate is unchanged.

## 10.9 The host test is kept in the repo

`tests/shader-host/` holds the transform, the composition script, the runner and the result
file. It downloads the 37 shaders from Kodi at run time; no Kodi file is copied into this
repository. See [11](11-phase1-test-specs.md) §11.5.

## Sources

- <https://github.com/KhronosGroup/glslang/releases/tag/16.7.0>
- <https://github.com/KhronosGroup/glslang/blob/main/README.md>
- <https://github.com/KhronosGroup/SPIRV-Registry> (SPIR-V environment rules for ES 310)
- <https://github.com/PS4-OpenGNM/opengnm>
- <https://github.com/PS4-OpenGNM/opengnm-psbc>
- <https://github.com/PS4-OpenGNM/vulkan-ps4>
- <https://github.com/markabrazuk336-maker/PS4GL_GNM>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/tree/master/samples>
- <https://github.com/xbmc/xbmc/blob/master/xbmc/guilib/Shader.cpp>
- <https://github.com/xbmc/xbmc/tree/master/system/shaders/GLES/2.0>
