# Mesa glrun on PS4 firmware 6.72 — V1-A build and static validation report

Status: **V1-A and V1-A2 complete. Nothing was run on the console.**
V1-A2 makes the environment shim fail-closed; see §13 for its changes and tests,
and the refreshed hashes in §1.
Scope: build, link, package and statically validate the upstream `glrun` probe
from the prebuilt `orbis-ports/mesa-ps4` release bundle.
V1-B (one controlled console run) is **not authorized** and did not start.

Labels used below:

- **Verified from source** — read in the named file at the named revision.
- **Verified from binary** — read out of an artifact with a standard tool;
  the command and its output are in `tests/mesa-glrun/logs/`.
- **Documented by maintainers** — stated by the upstream project.
- **Not verified** — outside what can be checked without the console.
- **Technical assessment** — my judgement, not a measurement.

---

## 1. Summary

| Question | Answer |
|---|---|
| Does the published bundle contain everything needed to link `glrun`? | Yes, except zlib, which the bundle also ships as a subproject. No Mesa build was done. |
| Does the link resolve cleanly? | Yes. 154 dynamic imports, all exported by 6.72 modules. |
| Is the `mincore` reference real in the final binary? | Yes, as a dynamic import, and 6.72 `libkernel` exports `mincore`. No stub was added. |
| Can the arena be limited to 256 MiB without touching Mesa? | Yes: `ORBIS_ARENA_MIB=256`, read before the first allocation. A small shim applies it because a PS4 title starts with no environment. |
| Can the 1024 MiB ladder start by accident? | No. The shim fails closed: no file, bad line, failed `setenv()`, or an arena value other than `256` ends the process with a klog message before Mesa starts. |
| Is the result packaged? | Yes: SELF + 47 MB fake PKG, validated with the project's own checker. |
| Was anything changed in Mesa, KodiPS4 or Stage C/D? | No. |

Artifacts (git-ignored, on the build machine):

```
tests/mesa-glrun/out/glrun.elf
tests/mesa-glrun/out/eboot.bin
tests/mesa-glrun/out/IV0000-MESA00001_00-MESAGLRUN0000001.pkg
```

| Artifact | Size (bytes) | SHA-256 |
|---|---|---|
| `glrun.elf` | 48,595,752 | `9b536d649dc1d37c96816ab4208bfac7b85fc795a63e506e82d791276d24bee4` |
| `eboot.bin` | 46,442,272 | `de6d7b62cff74513f56bbc713e2536cc483e837182e372b85c2d6937c51dc647` |
| PKG | 48,824,320 | `579833a067613fe2146f09d247a397afe265fc259e2260ebeee9ca30312408e1` |

**Verified from binary:** sizes and hashes above (`stat`, `sha256sum`).

---

## 2. Exact revisions and toolchain

| Piece | Exact value | How it was checked |
|---|---|---|
| Mesa | `1a59cc147b54e3970814b37313e2f27357672e9d`, version 26.3.0-devel | bundle `manifest.txt`; `git rev-parse` of the source tree; the build script fails if they differ |
| Release bundle | `orbis-mesa-1a59cc147b54`, built `2026-09-18T13:33:59Z`, 171 files, 91,308,630 bytes | `manifest.txt`, `find`, `du -sb` |
| orbis-compat | `314078413251644820955bd09335836ad19f88bd` | built in a separate git worktree at that commit; `liborbis-compat.a` linked from there |
| orbis-porting-kit | `213b0c38ff25ea7ca402c8844a6494086d0f1cae` | `cmake/orbis-tls.ld` and `scripts/ps4/make-pkg.sh` from that tree |
| OpenOrbis SDK | v0.5.4 | **Documented by maintainers** (bundle manifest `openorbis-sdk-tag`) and project docs; the SDK tree carries no version file |
| clang / clang++ | 18.1.8 | `clang --version` |
| ld.lld | LLD 18.1.8 | `ld.lld --version` |

The bundle's `manifest.txt` also records
`orbis-compat-include-sha256=d1e059d5…6cf5`. The algorithm that produced that
digest is not published, so I could not recompute it. Instead the build script
asserts that the git commit of the orbis-compat tree equals
`orbis-compat-commit=` from the manifest, which is the stronger statement: the
headers come from the same commit the bundle was built against.
**Verified from source.** The digest itself: **not verified**.

`build.sh` also refuses to run if the Mesa checkout is not the manifest's
`mesa-commit`. `glrun.c` is compiled in place from that checkout; its SHA-256
is `88f34607ca6ed2acb1c297bb5f1d04d14ed21e89a792bfdd3c0fb7523fd961a8`, the same
blob at `1a59cc1`. **Verified from source.**

---

## 3. What the bundle does and does not provide

It provides, under `build-orbis/`:

| Archive | SHA-256 |
|---|---|
| `src/egl/libEGL.a` | `5962ad85de129bcd13da480517d0e780e3b3980c1bbb4fce1d5388c5eb6aa319` |
| `src/mesa/glapi/es2api/libGLESv2.a` | `1c14837a9f0a2692327f3a7e73add19be48c002dd6bfed094aff479a3e8240b1` |
| `src/mesa/glapi/es1api/libGLESv1_CM.a` | `cc99f5e90897c9063d5b42d8d8f52548161edcc49b9150a1a7ece1e3b6b8dc3f` |
| `src/gallium/targets/dri/libgallium-26.3.0-devel.a` | `c5600fe900c14f4de8f7a5ef11f4e30a2c4c023450c4d65390aaa4663461b507` |
| `src/amd/vulkan/libvulkan_radeon.a` | `8145f8477e08b391cd9e50bb3e30c9d542f7ac13f731077ddefd7e0ddef37267` |
| `subprojects/zlib-1.3.1/libz.a` | `86c07a363639e871c41f7f024ca0e6e2d906f18e621ada54c2eff10788337ce0` |

It also carries `include/` (EGL, GLES2, GLES1, Vulkan headers).

It does **not** provide:

- a `liborbis-compat.a` — that is a separate repository and was built here at
  the bundle's own commit;
- the packaging script that upstream `glrun.sh` tells the reader to run
  (`scripts/ps4/make-pkg.sh` of that repository); the porting kit has a script
  of the same name and path, and that is what this build uses;
- `zlib` on the link line. See §4.

---

## 4. Build and link

`tests/mesa-glrun/build.sh` is the whole procedure. It does not modify Mesa,
KodiPS4, Stage C or Stage D. Two things had to be worked out, and one small
shim was added.

### 4.1 zlib

The first link failed with seven undefined symbols, all from Mesa's vendored
zlib use:

```
deflateInit_ deflate deflateEnd inflateInit_ inflate inflateEnd crc32
```

referenced by `compress.c.o` / `crc32.c.o` in both `libEGL.a` and
`libvulkan_radeon.a`. The upstream `glrun.sh` never hits this because its Mesa
build directory resolves zlib elsewhere. The bundle ships
`subprojects/zlib-1.3.1/libz.a`; adding it inside the existing
`--start-group` closed the link. **Verified from binary** (link exit 0).

### 4.2 Link order

The order is upstream's, and it matters:

```
glrun.o ps4_app.o orbis_netlog.o envfile.o
  --start-group libEGL.a libGLESv2.a libGLESv1_CM.a libgallium-*.a libz.a
  --whole-archive libvulkan_radeon.a --no-whole-archive
  --end-group -lorbis-compat -lc -lkernel -lc++ -lSceNet -lSceGnmDriver -lSceVideoOut
  crt1.o
```

`--whole-archive` on the ICD is required: its entry-point table uses weak
references, and without it the table is all NULL and the program jumps to
address zero. `--allow-multiple-definition` is required because libgallium
carries its own copy of parts of the Vulkan runtime. Both are documented at
length in upstream `glrun.sh` and are reproduced, not guessed.
**Documented by maintainers.**

### 4.3 The one added source file

`tests/mesa-glrun/src/envfile.c` exists because a PS4 title starts with no
environment, and the probe's knobs (`ORBIS_ARENA_MIB`, `MESA_LOG_LEVEL`) are
read with `getenv()` inside the executable. Mesa is linked into this
executable, so a `setenv()` from this file reaches it.

The natural mechanism, a constructor in `.init_array`, **does not work with
this toolchain**: its `_init` is `xor %eax,%eax; ret`, so registered
constructors never run. **Verified from binary** (`objdump` of `_init` in the
linked ELF). So `glrun.c` is compiled with `-Dmain=glrun_main` — no edit to the
file — and `envfile.c` supplies `main`, applies `/data/orbis-env.txt` in the
grammar compat documents, then calls `glrun_main()`.

As of V1-A2 the shim reads **one** file, `/data/orbis-env.txt`, applies every
value with `setenv(..., 1)` so the file wins, and refuses to continue on any
failure. §13 has the contract and the host tests.

This code builds and is linked in the right place (**verified from binary**:
`main` is in `envfile.o` and calls `glrun_main`), and its failure and success
paths are covered by host tests, but it has **not** run on the console. The
proof that it worked will be its own klog line before `glrun_main`, and then
the driver's `orbis-drm: ORBIS_ARENA_MIB=256 - the ladder is skipped`.

---

## 5. The `mincore` question

The earlier report recorded a strongly undefined `mincore` in `libEGL.a`.
Investigation:

1. **Where it comes from.** `main_eglglobals.c.o` in the bundle's `libEGL.a`
   has `U mincore`. **Verified from binary** (`nm -A`).
2. **It survives the link.** The final ELF has a `GLOBAL` `UND` symbol
   `mincore`, a `JUMP_SLOT` relocation against it, and a PLT entry.
   **Verified from binary** (`nm -u`, `readelf -r`, `readelf --dyn-syms`).
3. **The OpenOrbis libc does not define it.** `libc.a` contains `mincore.lo`,
   but that object is empty: no symbols, empty `.text`.
   **Verified from binary.**
4. **The firmware does.** `idc/ps4libdoc`'s 6.72 `libkernel` dump exports
   `mincore`. `libkernel.so` is already a `NEEDED` entry of this ELF, so the
   console loader can resolve the import there. **Verified from binary**
   (firmware dump and `readelf -d`).
5. **`mmap` and `munmap` behave the same way** in this link and are likewise
   exported by 6.72 `libkernel`.
6. **No stub was added and no check was weakened.** Nothing returns success
   unconditionally. Whether Mesa calls `mincore` on this path is **not
   verified**; its presence is harmless because the firmware provides it.

`check-imports.py` reports all 154 imports against the dumps; `mincore`,
`mmap` and `munmap` are among the 131 that 6.72 `libkernel` exports.

---

## 6. Memory configuration

**Mechanism.** `ORBIS_ARENA_MIB=<n>` replaces the whole ladder with one size.
The parse is at `src/amd/common/ac_orbis_drm.c:5100-5112`; the ladder it
replaces is at `:3131`. **Verified from source.**

**Enforced before the first allocation.** The environment value is read before
the allocation loop; when it is set, only that one size is attempted. There is
no attempt at 1024 MiB first. **Verified from source.**

**Requested sizes with `ORBIS_ARENA_MIB=256`:**

| Item | Bytes | Notes |
|---|---|---|
| Arena request | 268,435,456 (256 MiB) | one `sceKernelAllocateDirectMemory`, 2 MiB alignment |
| Driver private slice | 33,570,816 (16 KiB + 16 × 2 MiB) | `ORBIS_ARENA_PRIVATE`, `:3682`; taken off the front |
| Left for RADV | 234,864,640 (≈224 MiB) | the arena minus the slice |

The code refuses an arena that cannot hold the slice plus one page, so 256 MiB
cannot trip that check. **Verified from source.**

**What is not reserved by this number.** Images and device-local buffers may go
to GARLIC memory outside the arena, on top of it. The driver logs the console's
own direct-memory pool size (`sceKernelGetDirectMemorySize`) before choosing a
rung. Whether 256 MiB is enough for EGL + zink + RADV + a 1920×1080 swapchain
is a **technical assessment**, not a measurement: the swapchain alone is a few
8.3 MB images. If 256 MiB is refused, there is **no fallback** — with the knob
set, the driver fails with `-ENOMEM` and creates no device. That failure is
safe and logged, but it ends the run.

**How the value reaches the driver.** A console has no shell. The build applies
`/data/orbis-env.txt` before `glrun` runs, and it does not start Mesa unless
`ORBIS_ARENA_MIB` is present and exactly `256` (§4.3, §13). The file to put on
the console:

```
MESA_LOG_LEVEL=info
ORBIS_ARENA_MIB=256
```

The prior report's 536 MB survived / 646 MB froze data point was measured on
firmware 9.00, so 6.72 remains untested. **Not verified.**

---

## 7. Build results

From `tests/mesa-glrun/logs/build.txt`:

```
ELF   48595752 bytes
EBOOT 46442272 bytes
PKG   48824320 bytes
SHA256 579833a067613fe2146f09d247a397afe265fc259e2260ebeee9ca30312408e1
```

The orbis-compat build at `3140784` ran its own checks first and reported
`all checks passed` (`logs/compat-build.txt`).

Nothing in this build needed a source patch to Mesa, `glrun.c`, KodiPS4 or the
SDK. The only new code is the env-file shim (now 200 lines, fail-closed) and its
host test, and the only compile-time change to the probe is
`-Dmain=glrun_main`.

---

## 8. Static validation

### 8.1 ELF

| Property | Value |
|---|---|
| Class / machine | ELF64, x86-64 |
| Type | `DYN` (position-independent executable) |
| Interpreter | `/libexec/ld-elf.so.1` |
| Program headers | 9 |
| Text segment file size | 0x2a38a04 (44,286,980 bytes) |
| Stack | `GNU_STACK` RW, no execute |
| TLS | 0x22a8 bytes |

**Verified from binary** (`readelf -h/-l`).

### 8.2 Imports and NIDs

`NEEDED`: `libkernel.so`, `libSceNet.so`, `libSceGnmDriver.so`,
`libSceVideoOut.so`. There is no `libc.so`: `sce_module/libc.prx` in the
package provides the C runtime, as in every OpenOrbis title.

154 global undefined dynamic symbols:

| Provider at 6.72 | Imports |
|---|---|
| `libkernel` | 131 (includes `mincore`, `mmap`, `munmap`, `pthread_*`) |
| `libSceGnmDriver` | 10 |
| `libSceVideoOut` | 7 |
| `libSceNet` | 6 |

of which 50 are `sce*` names. Every one of the 154 is exported by an
`idc/ps4libdoc` 6.72 dump. **Verified from binary**
(`logs/imports.txt`, `tests/mesa-glrun/check-imports.py`, exit 0,
"154 imports, 0 missing").

One further import is weak: `sceKernelInternalMemoryGetAvailableSize`. It is
also exported at 6.72, and a weak undefined symbol resolves to zero if it were
not, so it cannot block loading.

The 50 `sce*` imports, with the NID each name has in the 6.72 dumps, are in
`logs/nid_table.txt`. The NIDs are taken from the firmware tables, not computed
here, and no NID was invented. **Verified from binary.**

Note for the record: the earlier report counted 306 strong externals **in the
archives**. The linked executable imports 154, because most of the C symbols in
those archives are resolved from the SDK's static libc rather than from a
module.

### 8.3 SELF

`create-fself` produced `eboot.bin` with the SELF magic `4F 15 3D 1D`
(`0x4F153D1D`) and `glrun.oelf` (ELF OS/ABI 9, FreeBSD). **Verified from
binary.** That the console's loader accepts this fake signature on 6.72 is
**not verified** — it is the same `create-fself` invocation and `PAID` value
the working Stage A–D packages use, which is the only evidence available
without the console.

### 8.4 PKG

`app/tools/check_pkg.py` result (`logs/check_pkg.txt`):

```
Magic 0x7F434E54, Type 0x00000001, Entries 14
eboot.bin 46442272 bytes
sce_module/libc.prx, sce_module/libSceFios2.prx
sce_sys/about/right.sprx, sce_sys/param.sfo, sce_sys/icon0.png (512x512)
TITLE_ID MESA00001, CONTENT_ID IV0000-MESA00001_00-MESAGLRUN0000001
CATEGORY gd, APP_TYPE 1, ATTRIBUTE 0
RESULT: PKG structure, metadata and identifiers OK
```

**Verified from binary.** PKG integrity here means structure and metadata; it
does not predict whether 6.72 will mount and launch it.

The existing KodiPS4 PKG was not touched. The test uses its own TITLE_ID, so it
can be installed next to the Kodi packages.

---

## 9. What the program will report

The probe is upstream's, unchanged in behaviour:

1. `ps4_app_init("glrun", "gl-first-frame")` — log tee to klog and UDP.
2. `eglGetDisplay`, `eglInitialize`, then `EGL_VENDOR`, `EGL_VERSION`,
   `EGL_CLIENT_APIS`.
3. `eglChooseConfig` (RGBA 8/8/8, window surface, ES2) and the chosen config.
4. `eglCreateWindowSurface` with native window `(EGLNativeWindowType)1` — the
   value is ignored by `platform_orbis` but must be non-zero.
5. `eglCreateContext` (ES2), `eglMakeCurrent`, then `GL_VENDOR`,
   `GL_RENDERER`, `GL_VERSION`, `GLSL`.
6. 60 frames: `glClearColor` + `glClear`, `glFinish`, `glReadPixels` of the
   centre pixel, compare, then `eglSwapBuffers`. Frame 0 and any mismatch go to
   klog; the rest go to UDP only.
7. `RESULT: n matched, n mismatched, n swap failure(s)` and a `VERDICT` line.
8. Teardown, which is itself part of the test.

`wsi_orbis` prints which presentation path it took: zero-copy scan-out, the
GARLIC copy fallback, or a refusal with a code. A successful
`eglSwapBuffers` is **not** evidence that a frame reached the TV; only the
scan-out line plus eyes on the display are.

`GL_RENDERER` naming zink over RADV over Liverpool, plus matching readbacks,
is the only claim this probe can make about GPU rendering.

---

## 10. Risks for V1-B

| Risk | Likelihood | Effect | Mitigation |
|---|---|---|---|
| PKG installs but the loader rejects the SELF at 6.72 | Low | "Cannot start the application", no klog | Same `create-fself` recipe and `PAID` as the working Stage A–D packages |
| 256 MiB arena refused, no fallback | Medium | EGL init fails, run ends cleanly | Error is logged; retry with `ORBIS_ARENA_MIB=512`, one step at a time |
| `gd` category is not enough for a GPU title | Medium | Black screen or early exit | Change only CATEGORY to `gde`, as Stage C's experiment did |
| Env file is missing, unreadable, malformed or wrong | Low | Shim prints a klog `FAIL` line and exits before Mesa; no GPU allocation | Read the klog `glrun-env:` lines; fix the file and reinstall nothing |
| Shim approves but the driver still uses 1024 MiB | Very low | The over-large map that froze a console once | The driver's next line says `ORBIS_ARENA_MIB=256 - the ladder is skipped`; stop if it does not |
| Mesa submits commands the driver does not complete | Medium | Fence never signals, app idles | `ORBIS_WATCHDOG`, `MESA_LOG_LEVEL=info`; do not repeat automatically |
| Swapchain images rejected by VideoOut | Medium | `eglSwapBuffers` fails, no picture | Log line gives the VideoOut error code |
| 47 MB package / 46 MB eboot load slowly or fail to allocate | Low | Long load, possible memory pressure | Nothing else running; expect slow first launch |
| User's console state changes | — | — | No firmware, GoldHEN or configuration change; nothing overwritten |

---

## 11. Unresolved issues

1. **The env-file shim is proven on the host, not on hardware.** Its failure
   paths and success path pass 14 host cases (§13), but the PS4 side is
   unproven. V1-B must see the `glrun-env: OK …` line and then the driver's
   `ORBIS_ARENA_MIB=256 - the ladder is skipped` line before trusting the rest
   of the run.
2. **256 MiB is chosen, not measured.** It is a **technical assessment** based
   on RADV's rings, the 32 MiB private slice and a 1920×1080 swapchain. If EGL
   fails with `-ENOMEM`, the next step is 512 MiB, not a source change.
3. **CATEGORY `gd`.** The OpenOrbis Piglet sample uses `gde`, and Stage C ran
   that as its one controlled experiment. The packages proven to launch in
   this project use `gd`, which is what `glrun` is packaged with here. Which
   one a RADV/Zink/Vulkan title needs at 6.72 is unknown.
4. **`mincore` is exported, but whether Mesa calls it is unknown.** If it is
   called on a path that matters, the firmware implementation decides the
   result. No stub was added.
5. **The SELF signature path is assumed, not observed, at 6.72.** It is the
   same recipe as the working packages, and nothing more can be checked
   statically.
6. **The bundle's include digest** (`orbis-compat-include-sha256`) could not be
   recomputed; revision equality was asserted instead.
7. **The porting kit's `make-pkg.sh` names files that may move.**
   `libc.prx` / `libSceFios2.prx` come from `$SDK/src/modules`, and
   `right.sprx` is passed with `--extra`. Both exist in this v0.5.4 tree.

---

## 12. V1-B, when it is authorized

Not started. When the user approves, one run, with:

- the exact PKG above (SHA-256 `579833a0…`), installed next to Kodi, nothing
  overwritten;
- `/data/orbis-env.txt` containing `MESA_LOG_LEVEL=info` and
  `ORBIS_ARENA_MIB=256`; the `glrun-env: OK` klog line must appear before any
  driver line, or the run is void;
- klog capture plus UDP netlog on port 18194;
- no other experimental GPU title running.

Stop conditions: any freeze, GPU timeout, or absence of the
`ORBIS_ARENA_MIB=256` line. Do not repeat after a crash.

Success will be reported in the separate categories the request lists: EGL
initialized, RADV initialized, Liverpool identified, GPU rendering verified (by
readback), GPU completion verified, CPU readback verified, swap calls verified,
and visible display verified — with the last one only if the frames were
actually seen on the TV.

---

## 13. V1-A2 — fail-closed environment shim

V1-A's shim loaded four files, ignored every failure, and always called
`glrun_main()`. A missing or wrong `ORBIS_ARENA_MIB` let the driver start its
1024 MiB ladder — the size that has frozen a console before.

### 13.1 Contract

`tests/mesa-glrun/src/envfile.c` now reads **one** file,
`/data/orbis-env.txt`, and requires all of the following:

1. The file opens for reading.
2. Every non-comment line has a key and an `=`, and no line is cut by the
   512-byte buffer.
3. `ORBIS_ARENA_MIB` appears, and its value is exactly `256`. This is checked
   before `setenv()`, so a wrong size never enters the environment.
4. Every `setenv(key, value, 1)` returns 0, and `getenv(key)` reads the same
   value back.
5. After the file is closed, `getenv("ORBIS_ARENA_MIB")` is exactly `256`.

If any step fails, the shim writes a `glrun-env: FAIL …` line, returns exit
status 1, and **does not call `glrun_main()`**. EGL, RADV and every direct
memory allocation are therefore never reached.

On success it writes
`glrun-env: OK /data/orbis-env.txt loaded, ORBIS_ARENA_MIB=256 verified -
entering glrun_main`, then calls `glrun_main()`.

### 13.2 Diagnostic mechanism

Chosen after reading the SDK header and the existing logger:

- `env/oo_ps4_toolchain/include/orbis/libkernel.h:27` declares
  `int32_t sceKernelDebugOutText(int32_t dbg_channel, const char* text, ...)`.
- `orbis-compat`'s `optional/ps4_app.cpp:186` uses
  `sceKernelDebugOutText(0, buf)` for klog lines, including those written
  before netlog exists.
- `orbis_log`/`ps4_log` are not usable here: they need `ps4_app_init()`, which
  `glrun_main()` calls, and this code must run first.

So the shim calls `sceKernelDebugOutText(0, "%s", msg)`. The import is already
present in the ELF and is exported by 6.72 `libkernel`; the import count is
unchanged at 154. **Verified from source and from binary.** No new function
signature, header or library was introduced.

### 13.3 Precedence, corrected

V1-A read `/data/orbis-env.txt`, then three legacy names, with
`setenv(..., 0)`. `overwrite = 0` means the **first** writer wins, so the
comment claiming a later file overrides an earlier one was wrong in two ways:
wrong order and, in practice, no override at all.

V1-A2 reads one file only, uses `setenv(..., 1)`, and then verifies with
`getenv()`. The file wins over a pre-set process value; a host test sets
`ORBIS_ARENA_MIB=1024` in the environment and confirms the run proceeds with
`256`. Unrelated files (`tempest-env.txt`, `retroarch-env.txt`,
`glcore-env.txt`) are no longer read.

### 13.4 Host tests

`tests/mesa-glrun/test-envfile.sh` compiles the real `envfile.c` for the host
(`-DENVFILE_HOST_TEST`, `-DENVFILE_PATH=<case>`, `-Dmain=envfile_main`) with
`-Wall -Wextra -Werror`, links `test/test_envfile.c` as the driver, and checks
both the exit path and the environment. Result
(`logs/envfile-tests.txt`): **all 14 cases pass**.

| Case | File | Expected |
|---|---|---|
| missing | no file | exit 1, `FAIL cannot open`, `glrun_main` not called |
| no-arena | `MESA_LOG_LEVEL=info` | exit 1, `FAIL … is missing` |
| wrong-arena | `ORBIS_ARENA_MIB=512` | exit 1, `FAIL … is not 256`, variable still unset |
| malformed | `MESA_LOG_LEVEL` | exit 1, `FAIL malformed line` |
| empty-arena | `ORBIS_ARENA_MIB=` | exit 1 |
| longline | 600-byte line | exit 1, `FAIL line too long` |
| good | `MESA_LOG_LEVEL=info` + `ORBIS_ARENA_MIB=256` | `glrun_main` called, `ARENA=256`, `LOG=info`, `OK` line |
| spaces | `  ORBIS_ARENA_MIB = 256 ` | same as good (both sides trimmed) |
| precedence | good file, process env `ORBIS_ARENA_MIB=1024` | `ARENA=256` |

A forced `setenv()` failure is not reproducible in a portable host test; that
return value is checked in the code but only by inspection.

### 13.5 Rebuild and revalidation

After the change, the ELF, SELF and PKG were rebuilt and every static check was
run again:

| Check | Result |
|---|---|
| Build (compile, link, `create-fself`, PKG) | exit 0 |
| Dynamic imports against 6.72 dumps | 154 imports, 0 missing |
| 50 `sce*` names against 6.72 NIDs | all found, no `?` |
| `check_pkg.py` | structure, metadata and identifiers OK, 14 entries |
| Host shim tests | 14/14 pass |

New artifacts:

| Artifact | Size (bytes) | SHA-256 |
|---|---|---|
| `glrun.elf` | 48,595,752 | `9b536d649dc1d37c96816ab4208bfac7b85fc795a63e506e82d791276d24bee4` |
| `eboot.bin` | 46,442,272 | `de6d7b62cff74513f56bbc713e2536cc483e837182e372b85c2d6937c51dc647` |
| PKG | 48,824,320 | `579833a067613fe2146f09d247a397afe265fc259e2260ebeee9ca30312408e1` |

The `eboot.bin` size is identical to V1-A and its hash is not: size equality
says nothing about which build is installed.

### 13.6 Limits of this change

- The shim proves the **process environment**, not the driver's parse. The
  driver's own line remains the final proof.
- Diagnostics are klog only. UDP netlog is not up this early, so the message
  must be read from klog.
- The `setenv()`-failure branch is checked by inspection, not by a test.
- Console behaviour of `sceKernelDebugOutText` before `ps4_app_init()` is
  **not verified** here; it is the same call `ps4_app.cpp` makes, and klog is
  available to a title from its first instruction.
