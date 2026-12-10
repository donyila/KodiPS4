# 12. Phase 0 review: findings and corrections

Date: December 2026. Scope: the nine Phase 0 documents, the root `LICENSE`, and the graphics
plan. Method: source and documentation reading, including the upstream Kodi source, the
OpenOrbis samples, and the OpenGNM / PS4GL_GNM repositories. No build, no toolchain install,
no console test. **Nothing in this review is a hardware result.**

The review found 1 licensing inconsistency, 3 technical errors, 1 overstated claim that made
the graphics plan look worse than it is, and 9 claims that Phase 0 stated as facts but that are
really community reports. All are corrected in the documents listed below.

## 12.1 Licensing (Task 2)

### The inconsistency

| File | Phase 0 said | Problem |
|---|---|---|
| `LICENSE` | Contains the GNU GPL version 2 text | Reads as GPL-2.0-**only** |
| `docs/06-licensing.md` | "License: GPL-2.0-or-later", "`LICENSE` at the root: GPL-2.0-or-later text" | Contradicts `LICENSE`; a license text cannot contain the "or later" grant |

**Resolved.** `LICENSE` keeps the verbatim GPLv2 text (editing it is not allowed). A new
`LICENSE.md` holds the version statement, the "or later" grant, the SPDX identifier and the
explanation. This is the same split Kodi uses. `docs/06` was rewritten to match and now explains
why "or later" is mandatory.

### Compatibility claims, checked

| Claim | Verdict | Basis |
|---|---|---|
| Apache-2.0 is incompatible with GPLv2 | Correct | FSF license list; Apache Foundation statement |
| Apache-2.0 is compatible with GPLv3, so "or later" resolves it | Correct | FSF: "Any GNU license, version N, subsumes the Apache 2.0 license provided N is at least 3" |
| GPLv3 is incompatible with GPLv2 by itself | Correct | FSF license list |
| "Samba / libsmbclient — GPL-3.0" | **Partly wrong** | Samba is mostly GPL-3.0-or-later, but **libsmbclient is LGPL-3.0-or-later**. Distributions record both for the package. Both work through GPLv3, and the LGPL adds a relink duty, not the full GPLv3 duty, on the library |
| "Never `--enable-openssl` with old FFmpeg" | **Removed** | The claim depended on a specific FFmpeg version. The rule that is always true is: never `--enable-nonfree`. That is what the document now says |
| OpenSSL 3.x is Apache-2.0 | Correct | OpenSSL 3.x license |
| libc++ is Apache-2.0 WITH LLVM-exception | Correct | LLVM license |
| OpenOrbis toolchain is GPL-3.0 | Correct | Repository `README` and `LICENSE` |
| Bundling `libScePigletv2VSH.sprx` / `libSceShaccVSH.sprx` is not acceptable | Unchanged | Proprietary Sony files |
| opengnm / psbc / PS4GL_GNM are MIT and contain no Sony code | Correct | Repository licenses |

**Claims deliberately not made.** The document does not say that the project is legally safe,
that calling undocumented firmware functions is permitted, or that a stub library is not a
derivative work. Those are listed as open questions for a lawyer in §6.8.

## 12.2 Technical errors found (Task 1)

### E1. "Kodi's shader variants cannot be enumerated" — wrong, and it changed the plan

Phase 0 (`docs/04` §4.2, `docs/07` §7.3, `docs/09` Q5) said Kodi assembles shader source at
runtime from `#define` combinations and that "we cannot enumerate them all without changing
Kodi". The implication was that only a runtime compiler or a hand-written shader set could work,
which pushed the graphics risk up.

What the source actually shows:

- The shaders are **37 files** in `system/shaders/GLES/2.0/`, written in GLSL ES 1.00
  (`#version 100`), not strings in C++.
- `CShader::LoadSource(file, prefix)` reads the file and inserts the prefix after the
  `#version` line. The prefix is a `#define` block, not a rewrite.
- The define set is bounded and comes from the renderer (pixel format, primaries, transfer
  function, tone map, dither, 10-bit). It can be dumped by instrumenting one debug build on a
  PC.

Consequence: a **build-time** shader cache is viable, and the shader set can be measured instead
of guessed. `docs/04`, `docs/05`, `docs/07`, `docs/08`, `docs/09` and the new `docs/10` now say
this. The risk rating for "Kodi's GLSL cannot be mapped to GNM" was lowered from medium-high to
medium, and the schedule was split: the GL subset is now the larger block.

### E2. OpenGNM was described wrongly

Phase 0 (`docs/02` §2.2 item 6, `docs/04` §4.2 table) said "opengnm / PS4GL_GNM: own GNM
command emission plus an offline GLSL→GCN compiler". That merges two different projects.

| Reality | Evidence |
|---|---|
| `opengnm` is a clean rewrite of the `sceGnm*` / `sceGpa*` API (207 functions). Its `orbis` backend **forwards to the firmware `libSceGnmDriver`**; it does not replace the driver | README, `docs/backends` |
| The shader compiler is a **separate** repository, `opengnm-psbc` (SPIR-V → PS4/PS5 binary, Mesa NIR + ACO, MIT) | `opengnm-psbc` README |
| `psbc` builds as `libpsbc.orbis.a` for the console, and `vulkan-ps4` uses it for **runtime** compilation on PS4, so it is not offline-only | `opengnm-psbc` README, `vulkan-ps4` README |
| On retail, **122 of 207** `sceGnm*` functions are stubs and about 85 are real | `OPENGNM_REWRITE_PLAN.md` |
| Hardware validation is **FW 9.00**, not 6.72 | `opengnm-psbc` README |

`docs/02`, `docs/03`, `docs/04` and `docs/10` now carry this. The practical effect: there are
three shader routes (build-time cache, runtime compile, fixed set), not two, and the firmware
version gap is now an explicit Phase 1 test (`t_gnm`).

### E3. The AudioOut call signature was misleading

`docs/04` §4.3 wrote `sceAudioOutOpen(0xff, …)`. The first argument is a **user id**. The sample
passes `ORBIS_USER_SERVICE_USER_ID_SYSTEM`. Also, the sample calls
`sceAudioOutOutput(handle, NULL)` before each data submission to block until the previous grain
is done — a detail the sink design needs. `docs/04` §4.5 now shows the verified call.

### E4. The OpenOrbis `graphics` sample is not a GPU sample

Phase 0 listed it under graphics evidence. It is a **CPU** renderer (Mandelbrot) that copies a
framebuffer into a `libSceVideoOut` buffer. It contains no GNM call and no shader. So it proves
VideoOut and flipping, not GPU rendering. `docs/02` §2.3 and `docs/10` §10.2 now say so. This is
exactly the confusion the task warned about: a working sample is not proof of shader
compatibility.

### E5. One unverifiable claim removed

Phase 0 listed "Piglet forces 1920x1080 and rejects other resolutions at swap; no
`glBlitFramebuffer`, no VAOs, no MSAA". It was not linked to a primary source we could re-read,
so it is removed. The Piglet points that remain are marked **[reported]**: `gde`-only, and no
shader compiler on retail. Phase 1 does not test Piglet; Phase 4 would.

## 12.3 Claims downgraded to "reported"

These were stated as facts in Phase 0. They are now labelled as community reports, and each has
a test or an owner phase.

| Claim | Where | How it gets settled |
|---|---|---|
| `gd` ≈ 4.5 GiB, `gde` ≈ 768 MiB | `02`, `04`, `07` | `t_pkg`, both categories |
| Piglet is `gde`-only | `02`, `04`, `05`, `07` | Phase 4, only if the GNM path fails |
| Piglet has no shader compiler on retail | `02`, `04` | Phase 4 |
| `psbc` output loads on 6.72 | new | `t_gnm` |
| `opengnm` works on 6.72 | `02`, `10` | `t_gnm` |
| 4 ms per 1080p YUV→RGB conversion on the CPU | `04`, `05` | Phase 4/6 measurement |
| 720p software decode is reliable | `07`, `08` | Phase 6 |
| libsmb2 gives working SMB on Orbis | `03`, `05` | Phase 7 |
| Orbis has an undocumented segment size limit | `09` Q4 | `t_pkg` (`readoelf` sizes), Phase 3 |

## 12.4 Document-by-document verdict

| Document | Verdict | Action taken |
|---|---|---|
| `01-kodi-architecture.md` | Accurate. The platform-interface list and the build layout held up | Small edits: shader loading mechanism, license path |
| `02-orbis-platform.md` | One wrong description (E2), missing firmware caveat | Rewritten §2.2 item 6, §2.3, §2.4 |
| `03-dependencies.md` | Mostly accurate; the FFmpeg license note was too specific | Fixed FFmpeg row; new §3.4 for the graphics-path libraries; cross-compile section renumbered to 3.5 |
| `04-graphics-audio-video.md` | Graphics section was the weakest part (E1–E4) | Graphics sections rewritten; audio call corrected |
| `05-component-matrix.md` | Decisions still valid; the "replace" row for GL was under-justified | Renderer row expanded; shader-path row added; §5.5 rewritten as three candidates |
| `06-licensing.md` | Inconsistent with `LICENSE`, one wrong license (Samba family), one stale flag claim | Rewritten |
| `07-feasibility-report.md` | Risk table and effort rows leaned on E1 | Risk rows updated, graphics effort split into back end and shader path |
| `08-roadmap.md` | Phase 1 had four tests, the task requires five; Phase 4 had the old two candidates | Phase 1 and Phase 4 rewritten |
| `09-open-questions.md` | Question 5 was phrased around the wrong model | Q5/Q6 rephrased; Q15–Q18 added |
| `LICENSE` | Reads GPL-2.0-only | Unchanged text (must not be edited); `LICENSE.md` added |

## 12.5 New documents

| File | Content |
|---|---|
| `LICENSE.md` | The "or later" grant and the SPDX identifier |
| `docs/10-shader-feasibility.md` | Answer to Task 5: reuse assessment, exact GLSL → PS4 path, unknown list, verification plan |
| `docs/11-phase1-test-specs.md` | Answer to Task 4: five test specs with APIs, build, expected output, console procedure, klog, pass/fail |
| `docs/12-phase0-review.md` | This file |

## 12.6 What the review could not check

1. **No console.** Every hardware statement is a report. `t_gnm` is the first real check.
2. **No build.** The claim that `glslang` + `psbc` handles all 37 files is a design expectation,
   not a result. It is the first step of the Phase 4 spike.
3. **No Kodi build.** The GL subset size (E1) is an estimate from reading the renderer sources.
   Phase 4 week 1 must measure it.
4. **Firmware 6.72 symbol list.** Each `sceGnm*`, `sceVideoOut*` and `sceAudioOut*` symbol in the
   test specs must be checked against the 6.72 `ps4libdoc` dump before the test is built.
5. **Legal reading.** `docs/06` is a technical reading, not legal advice. The open points are
   listed in §6.8.

## 12.7 Follow-up review (2026-12-10): corrections after host testing

This section records four more corrections. Three of them come from an actual host test with
real Kodi shaders and a real glslang release; the fourth is a licensing correction.

### E6. The proposed glslang command does not work on GLSL ES 1.00

§10.3 of the first version said to run `glslangValidator -V -S vert` on Kodi's shaders. Tested:

```
ERROR: #version: ES shaders for SPIR-V require version 310 or higher
ERROR: gles_shader.vert:21: '#version' : must occur first in shader
```

Two separate rules are broken: SPIR-V output needs ES 310 or newer, and in the ES profile
`#version` must be the first token, so Kodi's 20-line comment header is also an error.

**Fixed by a tested transform.** Results with glslang 16.7.0:

| Result | Count |
|---|---|
| Complete shaders converted and compiled to SPIR-V | 30 of 32 |
| Include-only fragments (no `#version`) | 5 |
| Failures | 2, both `samplerExternalOES` (Android-only, not applicable to PS4) |
| Composed video shader with real define prefixes | 5 of 5 |

Also required: `-G` (OpenGL flavour), because `-V` rejects Kodi's plain uniforms with
`'non-opaque uniforms outside a block'`. Commands, the full change list and the output are in
[10](10-shader-feasibility.md) §10.3–10.4 and in `tests/shader-host/results.txt`.

### E7. libc++ was wrongly listed as a GPLv3 trigger

§6.3 and `LICENSE.md` said libc++ forces the combined work to GPLv3. That is wrong. libc++ is
Apache-2.0 **WITH LLVM-exception**, and the exception explicitly permits combination with
GPLv2 code. LLVM's Developer Policy says the license lets you "combine LLVM with code licensed
under every other major open source license (including BSD, MIT, GPLv2, GPLv3…)".

What actually forces GPLv3 is **OpenSSL 3.x**, which is Apache-2.0 with no exception, and
GPL-3.0 code such as Samba. The documents now separate the two cases. The open point remains:
the FSF has published no opinion on the LLVM exception. See §6.2 of [06](06-licensing.md).

### E8. 37 files is not a variant enumeration

§10.5 previously treated the file list as if it covered the runtime set. It does not: each
program is a file plus a `#define` prefix plus inserted fragments. The document now says how
the variants are collected (instrument `CShader::Compile` in a Linux build and exercise a fixed
script), and what happens on a cache miss (fail the program visibly, log the hash and source;
never substitute a different shader).

### E9. The shader back end was assumed to work

§10.3 previously said `opengnm-psbc` would compile the SPIR-V. Tested: the host build fails at
commit `28697f0` (no `config.mak`; missing `u_format_gen.h`, `u_format_pack.h`,
`builtin_types.h`, `util/shader_stats.h`, `vk_struct_type_cast.h`; `pthread_barrier_t` needs
`_GNU_SOURCE`). 2 of 477 objects build; no library, no CLI.

**Effect on the rating.** The first version lowered the shader risk to "medium" and said the
GL subset was the larger unknown. That is now corrected: only the **front half** (GLSL →
SPIR-V) is measured. The **back half** (SPIR-V → PS4 shader binary) has no verified tool. The
shader path as a whole is **unproven**, and the Phase 4 gate is unchanged.

### Host test kept in the repository

`tests/shader-host/` holds `transform.py`, `compose.py`, `runner.py`, `run.sh`, `README.md` and
the last `results.txt`. The test downloads Kodi's shaders at run time; no Kodi file is copied
in. It is listed as test `t_shader_host` in [11](11-phase1-test-specs.md) §11.5 and does not
block the USB, audio or network tests.

## 12.8 Second follow-up (2026-12-10): the host test itself is corrected

The `t_shader_host` test was fixed in five places. The shader verdict does not change; the test
can now only report what it actually ran.

| # | Problem | Correction |
|---|---|---|
| E10 | The runner returned `0` while the PSBC back end was skipped, and its exit code also hid unexpected composed-shader failures | Exit codes: `0` PASS, `1` FAIL, `3` BLOCKED. Separate counters for transform, front end, composed shaders, flavour probes and back end. The result line prints `RESULT: PASS/FAIL/BLOCKED` and a status line per stage. A supplied `PSBC` that fails or is missing now gives exit 1 |
| E11 | The test downloaded from the moving `master` branch | The ref is resolved to a 40-character commit SHA, written to `results.txt`, and used for every download. `KODI_REF=<sha> ./run.sh` repeats a run |
| E12 | The `t_gnm` spec built its triangle with `-V` (Vulkan) only, and the host test had no `-G` control | Ten flavour probes, with the expected result per flavour: attributes-only files pass in both, `gl_VertexIndex` passes only with `-V`, plain uniforms pass only with `-G`. A Vulkan-only triangle is now explicitly not treated as Kodi evidence |
| E13 | The transform rewrote text inside comments and preprocessor lines, because it ran plain regexes over the whole file | The transform masks comments and directive lines (including `\` continuations) and rewrites code only. 13 unit tests in `test_transform.py` cover attributes, varyings, the fragment output, precision inside `#ifdef`, `texture2D`/`texture2DProj`/`textureCube`, comments, directives and identifiers |
| E14 | A `__pycache__/*.pyc` file was committed | Removed from version control; `__pycache__/` and `*.pyc` added to `.gitignore` |

Last run (2026-12-10, glslang 11:16.7.0, Kodi commit `9c3d30538c7d4585b8431cad0df0fac1f457a17a`):
front end PASS, composed shader PASS, flavour probes PASS, back end **SKIPPED** because
`opengnm-psbc` does not build at `28697f0`. Final status **BLOCKED**, exit code 3. A control run
with a stub `PSBC` gave `RESULT: FAIL`, exit code 1, and `psbc_fail=38`.

## Sources

- <https://github.com/KhronosGroup/glslang/releases/tag/16.7.0>
- <https://llvm.org/docs/DeveloperPolicy.html>
- <https://llvm.org/LICENSE.txt>
- <https://github.com/PS4-OpenGNM/opengnm-psbc>
- <https://github.com/xbmc/xbmc/blob/master/xbmc/guilib/Shader.cpp>
- <https://github.com/xbmc/xbmc/tree/master/system/shaders/GLES/2.0>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/blob/master/samples/audio-wav/audio-wav/main.cpp>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/blob/master/samples/graphics/graphics/main.cpp>
- <https://github.com/PS4-OpenGNM/opengnm/blob/main/OPENGNM_REWRITE_PLAN.md>
- <https://github.com/PS4-OpenGNM/opengnm-psbc>
- <https://github.com/markabrazuk336-maker/PS4GL_GNM>
- <https://www.gnu.org/licenses/license-compatibility>
- <https://packages.fedoraproject.org/pkgs/samba/libsmbclient>
