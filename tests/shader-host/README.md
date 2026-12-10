# Host-only shader conversion test (`t_shader_host`)

Part of Phase 1. It runs on the PC and needs no console. Specification:
[docs/11-phase1-test-specs.md](../../docs/11-phase1-test-specs.md) §11.5.
Analysis: [docs/10-shader-feasibility.md](../../docs/10-shader-feasibility.md).

## What it does

1. Downloads the 37 files in Kodi's `system/shaders/GLES/2.0/` from GitHub.
2. Converts each GLSL ES 1.00 shader to GLSL ES 3.10 (`transform.py`).
3. Compiles each one to SPIR-V with `glslangValidator -G --auto-map-locations`.
4. Reproduces Kodi's `InsertSource` composition for the video shader and compiles it with
   five real define prefixes.
5. If `PSBC` is set, feeds every SPIR-V module to `opengnm-psbc -4` and records the result.

No Kodi file is stored in this repository. The download is part of the test.

## Run

```sh
GLSLAYER=/path/to/glslangValidator ./run.sh
PSBC=/path/to/opengnm-psbc GLSLAYER=/path/to/glslangValidator ./run.sh
```

Environment: `KODI_REF` (branch or tag, default `master`), `WORK` (scratch dir),
`KEEP_WORK=1` (keep the converted sources and SPIR-V for inspection).

## Why the transform exists

`glslangValidator` rejects `#version 100` with SPIR-V output:

```
ERROR: #version: ES shaders for SPIR-V require version 310 or higher
ERROR: gles_shader.vert:21: '#version' : must occur first in shader
```

The second line appears because every Kodi shader starts with a 20-line comment, so `#version`
is not the first token. Both rules are in `docs/10` §10.3.

## Results of the last run

See [results.txt](results.txt). On 2026-12-10 with glslang 16.7.0:

- 30 of 32 complete shaders reach SPIR-V.
- 5 files are include-only fragments (no `#version`).
- 2 fail with `samplerExternalOES` (Android external textures, not applicable to PS4).
- 5 of 5 composed video variants reach SPIR-V.
- The `opengnm-psbc` step is **blocked**: the tool does not build at commit `28697f0`.

## Exit status

`0` when the SPIR-V stage meets the expected result (at most the 2 Android-only failures),
`1` otherwise, `2` when `glslangValidator` is missing. The `psbc` stage does not change the
exit status while the tool is blocked; the summary line records it.
