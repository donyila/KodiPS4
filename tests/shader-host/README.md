# Host-only shader conversion test (`t_shader_host`)

Part of Phase 1. It runs on the PC and needs no console. Specification:
[docs/11-phase1-test-specs.md](../../docs/11-phase1-test-specs.md) §11.5.
Analysis: [docs/10-shader-feasibility.md](../../docs/10-shader-feasibility.md).

## What it does

1. Runs `test_transform.py`, 13 unit tests for the transform. No network, no console.
2. Resolves `KODI_REF` (branch, tag or SHA) to a full commit SHA and downloads the 37 files in
   Kodi's `system/shaders/GLES/2.0/` **from that SHA**.
3. Converts each GLSL ES 1.00 shader to GLSL ES 3.10 (`transform.py`). Comments and
   preprocessor lines are not changed.
4. Compiles each one to SPIR-V with `glslangValidator -G --auto-map-locations`.
5. Reproduces Kodi's `InsertSource` composition for the video shader and compiles it with five
   real define prefixes. Any failure here is a test failure.
6. Compiles the five small `spirv-flavour/` shaders with both `-V` and `-G` and compares each
   result with the expected one.
7. If `PSBC` is set, feeds every SPIR-V module to `opengnm-psbc -4` and counts the result per
   flavour.

No Kodi file is stored in this repository. The download is part of the test.

## Run

```sh
GLSLAYER=/path/to/glslangValidator ./run.sh
GLSLAYER=/path/to/glslangValidator KODI_REF=9c3d30538c7d4585b8431cad0df0fac1f457a17a ./run.sh
PSBC=/path/to/opengnm-psbc GLSLAYER=/path/to/glslangValidator ./run.sh
```

Environment: `KODI_REF` (branch, tag or SHA; default `master`, always recorded as a SHA),
`PSBC` (back end binary), `WORK` (scratch dir), `KEEP_WORK=1` (keep the converted sources and
SPIR-V for inspection).

## Exit status

| Code | Meaning |
|---|---|
| 0 | PASS: front end, composed shader, flavour probes and back end all ran and passed |
| 1 | FAIL: an unexpected compile failure, a missing or failing `PSBC`, or a wrong flavour result |
| 2 | `glslangValidator` not found |
| 3 | BLOCKED: everything ran except the PSBC back end, which was skipped |

A run without `PSBC` never returns 0. The summary prints one status line per stage
(front end, composed, flavour probes, backend) and a final `RESULT: PASS|FAIL|BLOCKED` line.

## Why the transform exists

`glslangValidator` rejects `#version 100` with SPIR-V output:

```
ERROR: #version: ES shaders for SPIR-V require version 310 or higher
ERROR: gles_shader.vert:21: '#version' : must occur first in shader
```

The second line appears because every Kodi shader starts with a 20-line comment, so `#version`
is not the first token. Both rules are in `docs/10` §10.3.

The transform masks every comment and every preprocessor line before it rewrites anything, so a
word such as `varying` or `texture2D` inside a comment or a `#define` stays as it is. The one
deliberate move is the `#version` line, which goes to line 1 and changes to `310 es`.

## The two SPIR-V flavours

| Probe | `-V` (Vulkan) | `-G` (OpenGL) |
|---|---|---|
| `quad.vert`, attributes only | pass | pass |
| `tri.vert`, `gl_VertexIndex` | pass | fail (`gl_VertexIndex` is Vulkan-only) |
| `tri.frag`, fixed colour | pass | pass |
| `uniform.vert` / `uniform.frag`, plain uniforms | fail | pass |

Kodi uses plain uniforms, so its pipeline needs `-G`. A Vulkan triangle proves the back end
can run, not that Kodi's shaders compile.

## Results of the last run

See [results.txt](results.txt). On 2026-12-10, Kodi commit
`9c3d30538c7d4585b8431cad0df0fac1f457a17a`, glslang 16.7.0:

- Transform tests: 13/13.
- 30 of 32 complete shaders reach SPIR-V; 5 files are include-only; 2 fail with
  `samplerExternalOES` (Android external textures, not applicable to PS4) and are listed as
  expected failures.
- 5 of 5 composed video variants reach SPIR-V.
- 10 of 10 flavour probes match their expected result.
- The `opengnm-psbc` step is **blocked**: the tool does not build at commit `28697f0`
  (`util/shader_stats.h` is missing, among others). Result: `BLOCKED`, exit 3.

A control run with a stub `PSBC` that exits 1 gave `RESULT: FAIL`, exit 1, `psbc_fail=38`.
