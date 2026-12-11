# Stage D: PSBC build procedure and GNM triangle

## PSBC source

- Repository: `PS4-OpenGNM/opengnm-psbc`
- Commit: `28697f007862427ebec54388ec972ce6e3545912` (main)
- Do not change the upstream source.

## Host build procedure

1. Clone the repository to `/tmp/opengnm-psbc`.
2. Install host tools (system): Python 3.12.3, gcc/g++ 13.3.0, mako 1.4.3, PyYAML 6.0.4.
3. Provision glslang 16.7.0 from the official Khronos GitHub release (provides `glslangValidator`).
4. Optional: create a venv with meson 1.12.1 + ninja 1.13.2 (not required by `make`).
5. Regenerate the missing Mesa files by invoking the vendored official Python generators (Meson-equivalent commands): `u_format_gen.h`, `u_format_pack.h`, `u_format_table.c`, `gfx10_format_table.c`, `builtin_types.h/.c`, `shader_stats.h`, `format_srgb.c`, `vk_struct_type_cast.h`, `amd_cp_packets_gfx11.h`, `amd_cp_packets_gfx12.h`.
6. Edit `config.mak` (gitignored) to add:
   - `-D_POSIX_C_SOURCE=200809L` (fixes `pthread_barrier_t`)
   - `-DBLAKE3_NO_SSE2 -DBLAKE3_NO_SSE41 -DBLAKE3_NO_AVX2 -DBLAKE3_NO_AVX512` (portable blake3)
7. Build: `make -j4` produces `opengnm-psbc` and `libpsbc.a`.
8. Build Orbis library: `OO_PS4_TOOLCHAIN=... make -f Makefile.orbis -j4` produces `libpsbc.orbis.a`.

## Validation

- `python3 tests/verify_sb.py` -> `ALL TESTS PASSED` (8 shader stages).
- Compile reference shaders:
  - `glslangValidator -V tri.vert.glsl -o tri.vert.spv`
  - `glslangValidator -V tri.frag.glsl -o tri.frag.spv`
  - `opengnm-psbc -s vertex -f tri.vert.spv -o tri.vert.sb`
  - `opengnm-psbc -s fragment -f tri.frag.spv -o tri.frag.sb`
- Result: `tri.vert.sb` (296 bytes), `tri.frag.sb` (248 bytes), both with valid PSSL/GNM headers.

## Stage D application

- TITLE_ID: `KODI00004`
- CONTENT_ID: `IV0000-KODI00004_00-KODIGNMTEST00001`
- Shaders shipped as `assets/misc/tri.vert.sb`, `assets/misc/tri.frag.sb`, and `assets/misc/clear.frag.sb`, loaded from `/app0/assets/misc/`.
- The clear shader source is `assets/misc/clear.frag.glsl`; it is compiled with `glslangValidator -V clear.frag.glsl -o clear.frag.spv` and converted with `opengnm-psbc -s fragment -f clear.frag.spv -o clear.frag.sb` (248 bytes).
- Build: `make gnm` (with `OO_PS4_TOOLCHAIN`, clang 18, ld.lld 18, and the SSL compat lib on `LD_LIBRARY_PATH`).
- Package: `build/gnm/IV0000-KODI00004_00-KODIGNMTEST00001.pkg`.

## Firmware 6.72 risks

- The GNM path and the shader binaries were generated for PS4 base GPU (GFX7, `-4`). Firmware 6.72 compatibility of the GNM command submission sequence is unverified; only the submit/EOP pattern from the reference is reused.
- No speculative firmware patches were introduced.
