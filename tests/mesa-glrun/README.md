# mesa-glrun — independent Mesa/EGL smoke test for PS4 firmware 6.72

This directory builds and packages the upstream `glrun` probe from the
prebuilt `orbis-ports/mesa-ps4` release bundle. It is **not** part of KodiPS4
and shares no code with it.

Status: V1-A and V1-A2 (build, static validation, fail-closed environment shim)
are complete. Nothing here has run on a console. V1-B needs explicit approval.

## What it tests

`glrun.c` clears a window to one of six colours, calls `glFinish`, reads the
centre pixel back with `glReadPixels`, compares it, and calls
`eglSwapBuffers`, 60 times. It logs the EGL/GL strings first, so
`GL_RENDERER` names the stack that actually rendered.

It separates three claims that are often collapsed into one:

- GPU execution and completion: the readback matches because the GPU wrote it.
- CPU readback: `glReadPixels` returned data.
- Presentation: `eglSwapBuffers` returned true, and the scan-out path is
  printed by `wsi_orbis`. A successful swap does **not** prove a frame reached
  the TV.

## Exact inputs

| Piece | Revision / version | Where it comes from |
|---|---|---|
| Mesa | `1a59cc147b54e3970814b37313e2f27357672e9d` (26.3.0-devel) | manifest of the bundle; source tree for `glrun.c` |
| Release bundle | `orbis-mesa-1a59cc147b54`, built 2026-09-18T13:33:59Z | unpacked at `/tmp/om/orbis-mesa-1a59cc147b54` |
| orbis-compat | `314078413251644820955bd09335836ad19f88bd` | built locally into `build/liborbis-compat.a` |
| orbis-porting-kit | `213b0c38ff25ea7ca402c8844a6494086d0f1cae` | `cmake/orbis-tls.ld`, `scripts/ps4/make-pkg.sh` |
| OpenOrbis SDK | v0.5.4 (per the bundle manifest and project docs; the SDK tree has no version file) | `env/oo_ps4_toolchain` |
| clang / ld.lld | 18.1.8 | `env/llvm-18/bin` |

The build script refuses to run if the Mesa or orbis-compat checkout does not
match the revision written in the bundle's `manifest.txt`.

`glrun.c` is compiled straight from the Mesa checkout, not copied. Its SHA-256
at `1a59cc1` is `88f34607ca6ed2acb1c297bb5f1d04d14ed21e89a792bfdd3c0fb7523fd961a8`.

## Build

```sh
export PATH=$PWD/env/llvm-18/bin:$PATH
export LD_LIBRARY_PATH=$PWD/local-libs/root/lib/x86_64-linux-gnu
export OO_PS4_TOOLCHAIN=$PWD/env/oo_ps4_toolchain
tests/mesa-glrun/build.sh
```

`local-libs/root` holds `libtinfo.so.5`, which the prebuilt clang 18 needs on
Ubuntu 24.04. It is a local unpack, not a system install.

The packager needs OpenSSL 1.x for `PkgTool.Core`. `make-pkg.sh` looks for it;
if the host has none, unpack the Debian `libssl1.1` package into
`local-libs/openssl11` and point `PS4_PKGTOOL_OPENSSL_LIB` at
`local-libs/openssl11/usr/lib/x86_64-linux-gnu`.

Output goes to `tests/mesa-glrun/out/` (git-ignored):

- `glrun.elf` — linked PIE
- `eboot.bin` — fake-signed SELF
- `IV0000-MESA00001_00-MESAGLRUN0000001.pkg` — installable package

## Checks

```sh
# every dynamic import is exported by the 6.72 dumps
tests/mesa-glrun/check-imports.py tests/mesa-glrun/out/glrun.elf /tmp

# PKG structure, metadata, identifiers, contents
python3 app/tools/check_pkg.py \
  tests/mesa-glrun/out/IV0000-MESA00001_00-MESAGLRUN0000001.pkg \
  IV0000-MESA00001_00-MESAGLRUN0000001

# host-side tests of the environment shim (fail-closed paths, success path)
tests/mesa-glrun/test-envfile.sh
```

`/tmp` must hold the `idc/ps4libdoc` 6.72 dumps named `672_<module>.json`.
The results of the run made for V1-A are in `logs/`.

## Memory limit

The driver reserves one direct-memory arena. `ORBIS_ARENA_MIB=256` replaces
the 1024/512/256/128 MiB ladder with a single 256 MiB request, and it is read
before the first `sceKernelAllocateDirectMemory` call. 32 MiB + 16 KiB of that
arena is the driver's own private slice, so RADV gets about 224 MiB.

A PS4 title starts with no environment, so this build applies
`/data/orbis-env.txt` itself before `glrun` runs. The file is the format
orbis-compat documents. Put these lines on the console (FTP to `/data`):

```
MESA_LOG_LEVEL=info
ORBIS_ARENA_MIB=256
```

The shim is fail-closed. If the file is missing, unreadable, malformed or does
not set `ORBIS_ARENA_MIB` to exactly `256`, the program writes a
`glrun-env: FAIL …` line to klog, exits with status 1, and never calls
`glrun_main()`. Mesa, RADV and every GPU allocation are therefore never
started. On success the klog carries
`glrun-env: OK /data/orbis-env.txt loaded, ORBIS_ARENA_MIB=256 verified`
before the first driver line.

## Known limits

- CATEGORY is `gd`, the value proven to launch in this project. A GPU title
  might need `gde`; that is not established here.
- The arena request has no fallback when `ORBIS_ARENA_MIB` is set: if 256 MiB
  is refused, the device fails with `-ENOMEM` and no smaller size is tried.
- The env-file shim passes 14 host-side tests but has not run on hardware. The
  `glrun-env: OK … ORBIS_ARENA_MIB=256 verified` line, then
  `orbis-drm: ORBIS_ARENA_MIB=256 - the ladder is skipped`, are the proofs
  that it worked.
- The probe is 46 MB inside a 47 MB package. Load time on the console is
  unknown.
