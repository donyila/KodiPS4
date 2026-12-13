# Mesa-PS4 on Firmware 6.72: Compatibility and Deployment Prerequisites

Research report for KodiPS4. It answers one question: **can the published
`orbis-ports/mesa-ps4` release bundle realistically run on a PS4 Slim
(CUH-2116A, AMD Liverpool, firmware 6.72, GoldHEN 2.4b16.5)?**

This report changes no source file. It does not build Mesa, does not compile
`glrun`, and does not touch any KodiPS4 stage.

Companion reports:

- [`MESA_PS4_GPU_BACKEND_ANALYSIS.md`](MESA_PS4_GPU_BACKEND_ANALYSIS.md) —
  what the driver does and how it submits GPU work.
- [`JELLYFIN_PS4_SOFTWARE_RENDERING_ANALYSIS.md`](JELLYFIN_PS4_SOFTWARE_RENDERING_ANALYSIS.md)
  — the CPU-rendering fallback.

---

## 1. Executive summary

1. **Every PlayStation system function the bundle needs is exported by
   firmware 6.72.** The six prebuilt archives import exactly 27 `sce*`
   symbols. Each one is present in the 6.72 export tables of
   `libSceGnmDriver`, `libSceVideoOut` or `libkernel`, and each NID computed
   from the symbol name matches the NID the firmware exports.
   *(Verified from binary/metadata + Independently evidenced.)*
2. **Eleven of those 27 are already imported by a KodiPS4 binary that runs on
   the console today** (`artifacts/kodi-ps4-native.elf`, Stage A), so their
   imports resolve at 6.72 in practice, not only on paper.
   *(Verified from binary/metadata.)*
3. **The bundle was built with `orbis-compat` `3140784`, not the
   `6922a7b` the earlier documentation pins.** `3140784` is the *older*
   revision: `6922a7b` is 11 commits later and is the archived final state.
   The 11 commits change the C library overlay (`wchar_t` width, a libc
   split, a JIT arena), not the Sony API surface the two have in common.
   *(Verified from source.)*
4. **The bundle alone cannot build `glrun`.** It has no C runtime object, no
   `orbis-compat`, no `orbis-porting-kit` and no packaging files. Building
   needs the OpenOrbis SDK, `orbis-compat` and the porting kit as well.
   Nix is not required. *(Verified from binary/metadata.)*
5. **The 1 GiB allocation is an opening bid, not a requirement.** The driver
   tries 1024, 512, 256 and 128 MiB in order and keeps the first one the
   kernel grants; a failed rung is logged and skipped.
   *(Verified from source.)* A base PS4 gives a game about 4.5 GB of direct
   memory plus 1 GB of flexible memory. *(Independently evidenced.)*
6. **What cannot be settled without the console:** whether the kernel accepts
   the large first rungs on this machine, whether `sceGnmSubmitCommandBuffers`
   is permitted for a homebrew process at 6.72, and whether the GPU actually
   writes the fence memory. All three are hardware questions.
   *(Not verified.)*
7. **Recommendation: CONDITIONAL GO** for the bounded V1 test (build the
   unmodified `glrun`, package it, run it once at 6.72 with logging). The
   conditions are in §12.

---

## 2. Revisions examined

### 2.1 What was inspected

| Item | Value | How it was obtained |
|---|---|---|
| Mesa-PS4 commit | `1a59cc147b54e3970814b37313e2f27357672e9d` (branch `orbis`, 2026-09-18) | shallow clone in `env/mesa-ps4`, `git log` |
| Mesa version string | `26.3.0-devel` | `VERSION`, bundle manifest |
| Release bundle | `orbis-mesa-1a59cc147b54.tar.gz`, 15.8 MiB, 171 files, 91,308,630 bytes unpacked | `/tmp/om.tar.gz`, unpacked to `/tmp/om` |
| Bundle manifest commit | `mesa-commit=1a59cc147b54e3970814b37313e2f27357672e9d` | `manifest.txt` |
| `orbis-compat` used for the bundle | `314078413251644820955bd09335836ad19f88bd` | `manifest.txt` |
| `orbis-compat` pinned by earlier docs | `6922a7b6f4291a28edd239f1a4db50ed7aa00359` | `docs/16-ps4-graphics-research-and-mesa-build-findings.md` §7 |
| OpenOrbis SDK | `v0.5.4` (per manifest); local copy cannot self-report its tag | `manifest.txt`, `env/oo_ps4_toolchain` |
| Porting kit | `213b0c38` (`orbis-tls.ld`, `cmake/orbis.ini.in`) | `env/orbis-porting-kit`, `git log` |
| Firmware export database | `idc/ps4libdoc` branch `6.72`, tip `8533ec31614196413cadeae02ec0f3ba37f9e910` (2022-07-11) | GitHub raw JSON, see §13 |

### 2.2 Evidence labels used below

- **Verified from source** — read directly in the pinned Mesa or
  `orbis-compat` source.
- **Verified from binary/metadata** — read out of the bundle archives, the
  SDK stub libraries or the KodiPS4 artifact with `nm`, `ar`, `readelf`.
- **Documented by maintainers** — stated in a README, a manifest or a source
  comment by the fork's authors, without independent check.
- **Independently evidenced** — a third-party source (firmware export dump,
  shipped artifact, press report).
- **Not verified** — no evidence found; a console test is needed.
- **Technical assessment** — my judgement, not a measurement.

### 2.3 The NID scheme, because everything else depends on it

The OpenOrbis toolchain ships the SDK's system libraries as stub shared
objects whose symbols carry real names
(`nm -D env/oo_ps4_toolchain/lib/libSceGnmDriver.so` shows
`sceGnmSubmitCommandBuffers` and 235 more). The conversion from name to NID
happens at ELF→OELF time in `create-fself`. The SDK's own specification
states the rule and gives the reference implementation:

> the plaintext symbol name is taken and a hardcoded suffix (in the tool,
> defined as `nidSuffixKey`) is appended … This concatenated string is then
> hashed with SHA1, and the first 8 bytes are base64 encoded.

— `env/oo_ps4_toolchain/docs/MD/OELF Specification/PS4 ELF Specification - Dynlib Data.md`,
section "NID Table". The suffix is `518D64A635DED8C1E6B039B1C3E55230`.

Two consequences follow, and they drive the whole compatibility question:

1. An import is resolved by **NID**, not by name. A name that exists in a
   newer SDK is worth nothing if the firmware does not export its hash.
2. The hash is deterministic, so a static check is possible: compute
   `base64(SHA1(name + suffix)[0:8])` and look it up in a firmware dump.
   That is what §3 does. *(Verified from source: the rule is in the SDK doc;
   the implementation was re-created in Python and cross-checked against
   every name in the 6.72 dump — zero mismatches.)*

---

## 3. API and import compatibility matrix

### 3.1 How the import set was obtained

The bundle contains six static archives. Their **strong** undefined symbols
were collected with `nm --format=posix` and reduced to those not defined by
any of the six:

```
nm --format=posix <archive> | awk 'NF>=2 && $2=="U"{print $1}'   # strong undefined
comm -23 <that set> <all defined symbols in the six archives>
```

Result: **306 external symbols** — 27 `sce*` and 279 C/C++ library symbols.
*(Verified from binary/metadata.)*

The 27 are all in `libvulkan_radeon.a` (679 members). That is not an
accident: `glrun.sh` links that archive with `--whole-archive`, which pulls
every member and therefore every one of its undefined references.
*(Verified from source: `build-support/orbis/tools/glrun.sh:140-165`.)*

### 3.2 The matrix

Module and library version come from the 6.72 export tables. "Mesa call site"
is where the symbol is referenced in the pinned source. All 6.72 NIDs below
were confirmed twice: as the `hex_id` in the dump, and as the SHA-1 of the
name with the SDK suffix. *(Verified from binary/metadata + Independently
evidenced.)*

**libSceGnmDriver — module version 1.1, library `libSceGnmDriver` version 1
(236 exported symbols at 6.72)**

| Symbol | NID (hex) | Mesa call site | 6.72 |
|---|---|---|---|
| `sceGnmAreSubmitsAllowed` | `6F4F0082D3E51CF8` | `ac_orbis_drm.c:10419`, `wsi_orbis.c:662` | present |
| `sceGnmDrawInitDefaultHardwareState` | `21D7DFC1FDF287CB` | `ac_orbis_drm.c:9926` | present |
| `sceGnmDrawInitToDefaultContextState` | `F251F9E2C7E37E65` | `ac_orbis_drm.c:3975` (probe table) | present |
| `sceGnmFlushGarlic` | `881B7739ED342AF7` | `ac_orbis_drm.c:4158, 4200, 4362` | present |
| `sceGnmGetTheTessellationFactorRingBufferBaseAddress` | `967DF7CE306B7E39` | `ac_orbis_drm.c:3748` (probe) | present |
| `sceGnmSetHsShader` | `54936316DAA2179C` | `ac_orbis_drm.c:3858` (probe table) | present |
| `sceGnmSetLsShader` | `BDC91DCDB438E922` | `ac_orbis_drm.c:3859` (probe table) | present |
| `sceGnmSetVsShader` | `8008429FA5225386` | `ac_orbis_drm.c:3857` (probe table) | present |
| `sceGnmSubmitCommandBuffers` | `CF0634615F754D32` | `ac_orbis_drm.c:4159, 4201` | present |
| `sceGnmSubmitDone` | `CAF67BDEE414AAB9` | `wsi_orbis.c:664` | present |

**libkernel — module version 1.1, library `libkernel` version 1 (1024
exported symbols at 6.72)**

| Symbol | NID (hex) | Mesa call site | 6.72 |
|---|---|---|---|
| `sceKernelAllocateDirectMemory` | `AD35F0EB9C662C80` | `ac_orbis_drm.c:5146` | present |
| `sceKernelGetDirectMemorySize` | `A4EF7A4F0CCE9B91` | `ac_orbis_drm.c:5077` | present |
| `sceKernelMapDirectMemory` | `2FF4372C48C86E00` | `ac_orbis_drm.c:5162` | present |
| `sceKernelMapFlexibleMemory` | `21620105D4C78ADE` | `ac_orbis_drm.c:3494` (probe) | present |
| `sceKernelMmap` | `3C68501DDFDDCEFF` | `ac_orbis_drm.c:3508` (probe) | present |
| `sceKernelMprotect` | `BD23009B77316136` | `ac_orbis_drm.c:3491, 3567` | present |
| `sceKernelMunmap` | `71091EF54B8140E9` | `ac_orbis_drm.c:3315, 3392` | present |
| `sceKernelReleaseDirectMemory` | `301B88B6F6DAEB3F` | `ac_orbis_drm.c:5166` | present |
| `sceKernelUsleep` | `D637D72D15738AC7` | `ac_orbis_drm.c:268, 2132` | present |
| `sceKernelVirtualQuery` | `AD58D1BC72745FA7` | `ac_orbis_drm.c:3698` | present |

**libSceVideoOut — module version 0.0, library `libSceVideoOut` version 1
(138 exported symbols at 6.72)**

| Symbol | NID (hex) | Mesa call site | 6.72 |
|---|---|---|---|
| `sceVideoOutClose` | `BAAB951F8FC3BBBF` | `wsi_orbis.c:246` | present |
| `sceVideoOutGetFlipStatus` | `49B537770A7CD254` | `wsi_orbis.c:393, 451` | present |
| `sceVideoOutOpen` | `529DFA3D393AF3B1` | `wsi_orbis.c:287` | present |
| `sceVideoOutRegisterBuffers` | `C37058FAD0048906` | `wsi_orbis.c:336` | present |
| `sceVideoOutSetBufferAttribute` | `8BAFEC47DD56B7FE` | `wsi_orbis.c:332` | present |
| `sceVideoOutSetFlipRate` | `0818AEE26084D430` | `wsi_orbis.c:349` | present |
| `sceVideoOutSubmitFlip` | `538E8DC0E889A72B` | `wsi_orbis.c:893` | present |

Sources: `libSceGnmDriver.sprx.json`, `libkernel.sprx.json`,
`libSceVideoOut.sprx.json` at `idc/ps4libdoc` commit `8533ec3`.
Line numbers: `env/mesa-ps4` at `1a59cc1`, e.g.
[`ac_orbis_drm.c#L5146`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/ac_orbis_drm.c#L5146)
and
[`wsi_orbis.c#L893`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/vulkan/wsi/wsi_orbis.c#L893).

### 3.3 Static or dynamic?

All 27 are **dynamic** imports: the executable is statically linked against
Mesa, `orbis-compat` and the SDK's C library, but these 27 calls leave the
process and go to a system module loaded by the kernel. There is no
`dlopen` of a Sony library anywhere in this path.
*(Verified from source: `wsi_orbis.c` and `ac_orbis_drm.c` call them
directly; no `sceKernelLoadStartModule` appears in the six archives'
undefined set.)*

Diagnostic or optional imports: **none.** No `sceDbg*`, no
`libSceSysmodule`, no `libSceSystemService`, no profiling module. The only
optional dependency is `libSceNet`, and it comes from `glrun`'s log channel
(`orbis_netlog.cpp`), not from Mesa. *(Verified from binary/metadata: the
import list above is complete.)*

### 3.4 Already-proven imports

`artifacts/kodi-ps4-native.elf` (Stage A, built from this repository, run on
the console at 6.72) imports these 11 of the 27:

```
sceKernelAllocateDirectMemory sceKernelGetDirectMemorySize
sceKernelMapDirectMemory sceKernelReleaseDirectMemory
sceVideoOutClose sceVideoOutGetFlipStatus sceVideoOutOpen
sceVideoOutRegisterBuffers sceVideoOutSetBufferAttribute
sceVideoOutSetFlipRate sceVideoOutSubmitFlip
```

*(Verified from binary/metadata: `readelf -sW` on the artifact.)* These
binaries are installed and run on the console at firmware 6.72 — this is the
project's own recorded result
([`docs/16-ps4-graphics-research-and-mesa-build-findings.md`](../16-ps4-graphics-research-and-mesa-build-findings.md)
§4, "Confirmed on the user's console (firmware 6.72)") — so their imports
resolve at 6.72 on hardware. That is the strongest form of evidence available
without touching the console in this task.

The 16 not yet exercised by a KodiPS4 binary are the ten `sceGnm*` calls and
`sceKernelMapFlexibleMemory`, `sceKernelMmap`, `sceKernelMprotect`,
`sceKernelMunmap`, `sceKernelUsleep`, `sceKernelVirtualQuery`. Their NIDs are
documented at 6.72 (§3.2), but no KodiPS4 binary has called them.
*(Not verified on hardware.)* Stage D did call the `sceGnm*` family and
passed checkpoint 9, so those resolved — the failure was the fence, not the
import. *(Independently evidenced: Stage D log, `[FAIL] 10 … 0x00000009`.)*

---

## 4. The `orbis-compat` revision conflict

### 4.1 Which revision built the bundle

`manifest.txt` records `orbis-compat-commit=314078413251644820955bd09335836ad19f88bd`
and `orbis-compat-include-sha256=d1e059d5…`, plus the promise that every
name under `[orbis-compat-imports]` (`open`, `stat`, `fstat`, `fstatat`,
`unlink`, `rename`, `clock_gettime`, `pthread_create`, `orbis_sysconf`,
`_Znam`, `_Znwm`, `_ZnwmRKSt9nothrow_t`) is defined by that revision.
*(Documented by maintainers.)* A source check of both revisions confirms the
same files provide those wrappers (`src/orbis_stat.cpp`, `src/orbis_mmap.cpp`,
`src/orbis_thread.cpp`, `src/orbis_clock.cpp`, `src/orbis_sysconf.cpp`).

### 4.2 What the two revisions are

| | `3140784` | `6922a7b` |
|---|---|---|
| Date | 2026-09-18 14:40 +0200 | 2026-09-21 23:42 +0200 |
| Subject | `docs: the last of the tooling is gone from here` | `docs: archived, superseded by orbsdk` |
| Position | ancestor of `6922a7b`, 11 commits behind | final commit of the repository |
| `src/` files | 13 | 16 (+ `orbis_cxa_guard.c`, `orbis_jit.c`, `orbis_wchar32.c`) |

*(Verified from source: `git log 3140784..6922a7b` in `env/orbis-compat`.)*

So the documentation's pin is *newer* than the bundle's. The bundle is not
built from a "future" compatibility library; it was built from an earlier
one, three days before the fixes landed.

### 4.3 What changed, and whether it touches firmware compatibility

Diff `3140784..6922a7b`: 19 files, 137 insertions, 3,684 deletions. The
material changes:

1. **`wchar_t` is 32-bit** (`include/bits/alltypes.h`,
   `src/orbis_wchar32.c`). The comment in `alltypes.h` records the reason:
   the SDK's headers say 16-bit, clang and libc++ say 32-bit, and
   `wmemcpy`/`wcslen` from the SDK's `libc.a` therefore walked two-byte
   elements — a crash before `main()` in one port.
2. **A libc split** (`libc16` objects in `build.sh`): `regcomp`, `regexec`,
   `vfscanf`, `mbtowc` and `mbrtowc` are linked as renamed copies so the
   members compiled against the 16-bit typedef keep a 16-bit `mbtowc`.
   The same comment names this project: *"libgallium references regcomp
   (driconf), so every port with a graphics stack pulls regcomp.lo."*
3. **A shared JIT arena** (`src/orbis_jit.c`) and `include/orbis_jit.h`.
4. **`sys/dirent.h`**, a thread stack floor, and an archiver sanity check.

Firmware compatibility: **no new Sony API is called.**
`git grep -ohE '\bsce[A-Z][A-Za-z0-9]*'` over `src/ crt/ optional/ include/`
gives 45 names in `3140784` and 50 in `6922a7b`. The five extra are
`sceKernelJit`, `sceKernelJitCreateSharedMemory`,
`sceKernelMapNamedDirectMemory`, `sceKernelMprotect`,
`sceKernelQueryMemoryProtection`. Of these:

- `sceKernelJit` appears **only in comments** in `include/orbis_jit.h`
  ("nobody here has ever called one"), and it is absent from every firmware
  dump from 5.05 to 9.00 — it is not an import and would be a trap if it
  were.
- The other four are all exported at 6.72.

*(Verified from source + Independently evidenced.)*

### 4.4 Which revision is authoritative

**For building `glrun` against the prebuilt bundle: `3140784`.** It is the
revision whose header tree the manifest hashes, and the archive objects were
compiled against it. Mixing headers from `6922a7b` with objects built under
`3140784` changes `wchar_t` width across translation units, which is exactly
the class of bug that commit was written to fix.

**For a C++ consumer (Kodi), `6922a7b` is the better revision**: it removes
the 16-bit/32-bit `wchar_t` disagreement, and Kodi is C++ with `std::wstring`
in its path. Accepting it means adding the `libc16` objects to the link line
(`build.sh` explains why they exist and how they are placed).

**Either revision is compatible with 6.72 at the Sony-API level.**
*(Technical assessment, based on §4.3.)*

Note for KodiPS4: the application does **not** link `orbis-compat` today —
`app/Makefile` has no reference to it. Adding Mesa would add this dependency.
*(Verified from source.)*

---

## 5. Release bundle inspection

### 5.1 Inventory

`orbis-mesa-1a59cc147b54.tar.gz` → 171 files, 91,308,630 bytes:

| Path | Bytes | Members | Purpose in a glrun build |
|---|---|---|---|
| `build-orbis/src/amd/vulkan/libvulkan_radeon.a` | 36,395,132 | 679 | RADV + Orbis winsys + `wsi_orbis`; linked `--whole-archive` |
| `build-orbis/src/gallium/targets/dri/libgallium-26.3.0-devel.a` | 43,017,746 | 857 | Gallium, zink, kopper |
| `build-orbis/src/egl/libEGL.a` | 5,802,086 | 122 | EGL front end + `platform_orbis` |
| `build-orbis/src/mesa/glapi/es1api/libGLESv1_CM.a` | 70,802 | 3 | GLES1 stub (not needed by Kodi or glrun) |
| `build-orbis/src/mesa/glapi/es2api/libGLESv2.a` | 160,916 | 3 | GLES2 dispatch |
| `build-orbis/subprojects/zlib-1.3.1/libz.a` | 135,780 | 15 | zlib (already in the link line through the SDK) |
| `include/` | 5.7 MB | 164 | Mesa + Vulkan + GLES headers |
| `manifest.txt` | — | — | revisions, import list, `gllinkprobe=pass` |

*(Verified from binary/metadata: `find`, `ar t`, `du`.)*

Nothing else is in the archive: no `crt1.o`, no `liborbis-compat.a`, no
`orbis-tls.ld`, no `param.sfo`, no `.gp4`, no `.prx`, no prebuilt `eboot.bin`.
There is no executable of any kind, so no ELF inspection of a finished
`glrun` is possible from this bundle.

### 5.2 Toolchain metadata

The archive members carry `Ubuntu clang version 18.1.3 (1ubuntu1)` in
`.comment`, and no `/nix/store` path appears in the members sampled.
*(Verified from binary/metadata: `readelf -p .comment` on the two members
sampled.)* The build therefore did not need Nix.

### 5.3 Is the bundle sufficient to build `glrun`?

**No, and it does not claim to be.** Building needs, in addition:

| Component | Why | Where it comes from |
|---|---|---|
| OpenOrbis SDK `v0.5.4` | headers, `crt1.o`, `libc.a`, `libm.a`, `libc++.a`, `libkernel.so` stubs, `create-fself` | `env/oo_ps4_toolchain` |
| `orbis-compat` `3140784` | `liborbis-compat.a`, `include/`, `optional/ps4_app.cpp`, `optional/orbis_netlog.cpp`, `include/orbis_prefix.h` | `env/orbis-compat` |
| `orbis-porting-kit` `213b0c38` | `cmake/orbis-tls.ld`, `cmake/orbis.ini.in` | `env/orbis-porting-kit` |
| `glrun.c`, `glrun.sh` | the program and the link recipe | `build-support/orbis/tools/` in Mesa |

Nix is **not** needed: the SDK is a prebuilt release tarball and the bundle's
objects are already compiled. *(Technical assessment based on §5.2 and the
link line in `glrun.sh`.)*

One mismatch worth recording: `glrun.sh:177` tells the operator the next step
is `scripts/ps4/make-pkg.sh`, and **no such file exists** in the tree at
`1a59cc1` (`grep -rn make-pkg` finds only that line). Packaging has to come
from KodiPS4's own recipe or from the OpenOrbis sample layout.
*(Verified from source.)*

---

## 6. ELF and import compatibility findings

### 6.1 Format

Objects are `x86_64-pc-freebsd12-elf` (ELF64, little endian, System V ABI,
`DYN` with `-pie`). The linker emits a plain ELF; `create-fself` converts it
to a fake-signed SELF (`--paid 0x3800000000000011`) and that is what
`eboot.bin` must be. A plain ELF renamed to `eboot.bin` installs and then
fails at launch with nothing in the log.
*(Documented by maintainers: `glrun.sh:167-176`.)*

### 6.2 How the imports are recorded

`glrun.sh` links with `-nostdlib -fuse-ld=lld -pie`, the kit's TLS linker
script, `--eh-frame-hdr`, `--no-rosegment`, `--error-limit=0`,
`--allow-multiple-definition`, and:

```
-Wl,--start-group libEGL.a libGLESv2.a libGLESv1_CM.a libgallium.a
   -Wl,--whole-archive libvulkan_radeon.a -Wl,--no-whole-archive
-Wl,--end-group  -lorbis-compat  -lc -lkernel -lc++ -lSceNet
-lSceGnmDriver -lSceVideoOut  crt1.o
```

*(Verified from source: `glrun.sh:158-165`.)*

The `-lSceGnmDriver -lSceVideoOut` arguments put those stub libraries on the
link line, but they are not what decides the import set — the archives'
undefined references do. This matters for risk: the 27 imports exist whether
or not the program ever takes that branch.

### 6.3 Whole-archive consequences

`--whole-archive` on `libvulkan_radeon.a` is not optional (the recipe explains
that weak `radv_*`/`wsi_*`/`vk_common_*` dispatch entries otherwise resolve to
zero and the program jumps to address 0). Its cost for this task:

- Every member of the ICD is extracted, so **every undefined reference inside
  the ICD must resolve** — including the VideoOut path, the arena code and
  the probes, even for a program that only clears a buffer.
- `--allow-multiple-definition` is required because `libgallium` carries a
  second copy of parts of the Vulkan runtime.
- Weak undefined symbols are harmless: the `annotate_*` Vulkan-layer trace
  hooks are weak undefined (lowercase `w`) in the archives, so the static link
  resolves them to zero and no import is created.
  *(Verified from binary/metadata.)*

### 6.4 What can be verified statically, and what cannot

| Question | Static answer | Method |
|---|---|---|
| Do the 27 Sony NIDs exist at 6.72? | **Yes** | hash of name vs. 6.72 export JSON |
| Does the SDK have stubs for all 27? | **Yes** | `nm -D` on `libSceGnmDriver.so`, `libSceVideoOut.so`, `libkernel.so` |
| Are the C library externals provided? | **Almost all**: `libc.a` defines `inotify_*`, `memfd_create`, `shmget/shmat/shmctl/shmdt`, `dlopen/dlsym/dladdr/dl_iterate_phdr`, `syslog`, `getpwuid_r`, `regcomp/regexec`, `newlocale`, `strtod_l`, `pthread_*`, `syscall` | `nm --defined-only libc.a` |
| Is any external missing? | **One suspicious case**: `mincore` is a strong undefined in `libEGL.a`, and `libc.a`'s `mincore.lo` defines nothing (extracted and inspected: no symbols). `libEGL.a` is not linked whole-archive, so the member may never be pulled — the maintainers record `gllinkprobe=pass`. **A link would confirm this in seconds; V1 does that.** | `nm`, `ar x`, `readelf -s` |
| Does the module table contain a version the firmware rejects? | **Not verified.** The dump reports `libSceGnmDriver` 1.1 / library version 1, and `libSceVideoOut` 0.0 / library version 1. The OELF import table records module and library names; whether the kernel enforces a version match on these two is not documented anywhere found. | — |
| Does the process need privileges for GNM submission? | **Not verified.** Stage D's submit was accepted, which suggests not. | console test |

### 6.5 Clearing the whole-archive trap

The practical check after any V1 link is: `nm -D <app.elf>` must show the 27
`sce*` names and no `annotate_*` left undefined, and `create-fself` must exit
0 and write an `eboot.bin` far larger than the plain ELF.
*(Documented by maintainers; the recipe's own note records a silent failure
mode where `create-fself` writes nothing and exits non-zero.)*

---

## 7. Memory requirements

### 7.1 The 1 GiB figure is a first attempt, not a requirement

`ac_orbis_drm.c:3131`:

```c
static const uint64_t orbis_arena_ladder[] = {
   1024ull * 1024 * 1024,
    512ull * 1024 * 1024,
    256ull * 1024 * 1024,
    128ull * 1024 * 1024,
};
```

The loop at `:5100-5175` walks the ladder:

```
sceKernelGetDirectMemorySize()                     -> direct_total
for each rung:  sceKernelAllocateDirectMemory(0, direct_total, want,
                                    ORBIS_DIRECT_ALIGN, type, &phys)
                if err:  log "-> 0x%08x, trying smaller"; continue
                sceKernelMapDirectMemory(&va, want, 0x33, 0, phys, 2 MiB)
                if err:  release, log, continue
                keep it and stop
```

`ORBIS_ARENA_MIB=<n>` replaces the ladder with one rung.
*(Verified from source.)*

- **Alignment / protection:** 2 MiB (`ORBIS_DIRECT_ALIGN`, `:3108`),
  `CPU_RW|GPU_RW = 0x33` (`ORBIS_GRAPHICS_PROT`, `:3110`).
- **Private slice:** 16 KiB + 16 × 2 MiB = **32 MiB + 16 KiB**, taken off the
  front of the arena for the fence ring and staging command buffers
  (`:3682`). The remaining arena *is* RADV's VA window.
- **Bus:** everything is `WB_ONION` (cached, coherent) by default;
  `ORBIS_ARENA_BUS=wc-garlic|wb-garlic` is an experiment that the source
  itself says is **not safe yet** (`:5140-5160`).
- **Both Onion and Garlic?** No. One arena on one bus. Garlic is used only for
  scan-out buffers, allocated separately in `wsi_orbis.c`. *(Verified from
  source.)*

### 7.2 How much direct memory a PS4 gives a title

| Source | Figure |
|---|---|
| PSDevWiki, *Console Information* | 8 GB GDDR5 unified; 2.5 GB reserved for the system, **4.5 GB for content/games, 1 GB flexible** |
| Digital Foundry / press, 2013 | 4.5 GB guaranteed, up to 5.5 GB with flexible memory |
| 4Gamer (PS4 Pro article) | base PS4: about 5 GB available to a game |
| KodiPS4 `docs/08-roadmap.md:633` | 6.72 `gd` category about 4.5 GiB, `gde` about 768 MiB (community figures) |

*(Independently evidenced.)* These are game budgets; a homebrew title
launched from the home screen runs under the same application budget unless
GoldHEN changes it, which GoldHEN does not document. **The exact number on
this console is unmeasured** — the driver prints it
(`orbis-drm: direct memory pool is %llu MiB`, `:5097`) and the first run
answers the question. *(Not verified.)*

### 7.3 Interaction with Kodi

- 1 GiB is not mandatory; the ladder drops to 128 MiB by itself.
- 128 MiB is still enough for RADV's rings, shader arenas and a handful of
  buffers — the source records 256 MiB as chosen for exactly that and only
  found tight when a 128 MiB-page allocator ran inside it.
- A Kodi-sized heap plus a 1 GiB arena is plausible on 4.5 GB of direct
  memory, but the arena is *reserved up front and never returned*: it is one
  `sceKernelAllocateDirectMemory` that lives for the process.
- Over-large requests are not free: the source records that
  `sceKernelMapDirectMemory` commits eagerly on this platform and that an
  over-large request **froze the console once** (`:3114-3130`).
  *(Documented by maintainers.)*
- Kodi's own memory ceiling (its `CApp` heap, its texture caches) is outside
  this report's scope. *(Not verified.)*

### 7.4 Configurable limits

| Knob | Effect | Status |
|---|---|---|
| `ORBIS_ARENA_MIB` | one arena size, ladder skipped | supported (`:5102`) |
| `ORBIS_ARENA_BUS` | `onion` (default) / `wc-garlic` / `wb-garlic` | experiment, unsafe per source |
| `ORBIS_INIT_HW_STATE` | prepend Sony's default GPU state | supported (`:9916`) |
| `ORBIS_DRM_TRACE`, `ORBIS_DUMP_SUBMIT`, `ORBIS_CMASK`, `ORBIS_TILE_MODE` | diagnostics | supported |

The allocator code must not be modified in this task; all of the above are
runtime knobs, which is why the risk in §11 is manageable.

---

## 8. `glrun` deployment checklist (for V1)

Nothing here was executed. This is the build list derived from
`glrun.sh:34-177` and `glrun.c`.

### 8.1 Source files

| File | Role |
|---|---|
| `build-support/orbis/tools/glrun.c` | the probe: EGL init, ES2 context, `glClear`, read-back, flip |
| `orbis-compat/optional/ps4_app.cpp` | `ps4_app_init`, log channel |
| `orbis-compat/optional/orbis_netlog.cpp` | UDP log to `<host>:<port>` |

### 8.2 Static libraries, in link order

```
--start-group
  build-orbis/src/egl/libEGL.a
  build-orbis/src/mesa/glapi/es2api/libGLESv2.a
  build-orbis/src/mesa/glapi/es1api/libGLESv1_CM.a
  build-orbis/src/gallium/targets/dri/libgallium-26.3.0-devel.a
  --whole-archive build-orbis/src/amd/vulkan/libvulkan_radeon.a --no-whole-archive
--end-group
-lorbis-compat          (-L<orbis-compat>/build)
-lc -lkernel -lc++      (-L<SDK>/lib)
-lSceNet -lSceGnmDriver -lSceVideoOut
<SDK>/lib/crt1.o
```

*(Verified from source. `glrun.sh` uses `${SDK}/lib/crt1.o` at the end of the
line; the archive order inside the group is the one written there.)*

### 8.3 Compiler and linker options

```
clang  --target=x86_64-pc-freebsd12-elf --sysroot=<SDK> -fPIC -funwind-tables
       -D__PS4__ -DPS4 -D__ORBIS__ -D_BSD_SOURCE=1 -O2
       -isysroot <SDK> -isystem <compat>/include -isystem <SDK>/include
       -I<mesa-tree>/include
clang++ (for the two .cpp files)
       -isystem <SDK>/include/c++/v1 -isystem <compat>/include
       -isystem <SDK>/include -include orbis_prefix.h -std=c++17
link:  -nostdlib -fuse-ld=lld -pie -Wl,-m,elf_x86_64
       -Wl,--script=<kit>/cmake/orbis-tls.ld -Wl,--eh-frame-hdr
       -Wl,--no-rosegment -Wl,--error-limit=0 -Wl,--allow-multiple-definition
fself: <SDK>/bin/linux/create-fself -in=app.elf -out=app.oelf
       --eboot eboot.bin --paid 0x3800000000000011
```

*(Verified from source: `glrun.sh:70-76, 158-176`.)*

### 8.4 Required headers and definitions

- Mesa: the bundle's `include/` (EGL, GLES2/3, `KHR/khrplatform.h`,
  `drm-uapi/`).
- `orbis-compat/include/` — in particular `orbis_prefix.h` (the two type
  headers the SDK's own headers assume) and `ps4_app.h`.
- SDK `include/orbis/*`.

### 8.5 Required runtime files (inside the PKG)

Following this repository's own packaging recipe
([`app/Makefile`](https://github.com/donyila/KodiPS4/blob/776f221/app/Makefile)):

```
eboot.bin
sce_module/libc.prx
sce_module/libSceFios2.prx
sce_sys/about/right.sprx
sce_sys/param.sfo      (TITLE_ID matching [A-Z]{4}[0-9]{5})
sce_sys/icon0.png
```

packed with `create-gp4 --content-id=… --files "…"` then
`PkgTool.Core pkg_build pkg.gp4 .`. A PKG without `libc.prx`,
`libSceFios2.prx` and `right.sprx` installs and then fails at launch with
"The data is corrupted". *(Verified from source: `app/Makefile:107-120,
227-235`.)* No extra `.prx` is needed for Mesa: the 27 imports come from
system modules the kernel already has.

### 8.6 Runtime configuration

| Variable | Purpose | Suggested first run |
|---|---|---|
| `MESA_LOG_LEVEL=info` | turns on `mesa_logi` lines, including the arena rung and the scan-out path | set |
| `ORBIS_ARENA_MIB` | pin one arena size | unset (use the ladder) |
| `ORBIS_ARENA_BUS` | bus experiment | unset (WB_ONION) |
| `ORBIS_INIT_HW_STATE=1` | prepend Sony's default GPU state | try if the EOP fence never lands |
| `PS4_NETLOG_HOST`, `PS4_NETLOG_PORT` | where the UDP log goes | build-time, default `192.168.100.1:18194` |

*(Verified from source: the driver reads them with `getenv`. How a value
reaches a packaged title at 6.72 — launch parameter, GoldHEN, or compiled-in
default — is outside this report and **not verified**.)*

### 8.7 What the first log line decides

`wsi_orbis` announces the presentation path before anything else matters:

```
scan-out up - WxH pitch P, N swapchain buffer(s), A8B8G8R8_SRGB linear   <- zero copy
scan-out up - ... N GARLIC buffer(s) ... one full-screen copy per frame  <- fallback
video-out refused the swapchain's own images (0x........)                <- and why
```

*(Documented by maintainers: `glrun.c:1-30`.)*

---

## 9. Risk assessment

Ranked by likelihood × impact, with the evidence behind each rank.

| # | Risk | Likelihood | Impact | Evidence |
|---|---|---|---|---|
| 1 | Console freezes or hard-locks during the first arena allocation | Medium | High (power cycle, no log) | source records that an over-large `sceKernelMapDirectMemory` froze this console before (`ac_orbis_drm.c:3114`) |
| 2 | Submission is accepted but the GPU never writes the fence (the Stage D failure repeats) | Medium | Medium (V1 gives no frame, but names the cause) | Stage D `0x9` sentinel; Mesa's own record of a wrong EOP selector (`:10054`) |
| 3 | VideoOut refuses the swapchain's images | Medium | Low (fallback copy path) | `wsi_orbis_scanout_present` (`wsi_orbis.c:592`) copies from a WC_GARLIC buffer when the swapchain images are refused; the log says which path ran |
| 4 | A framework import absent or a version mismatch at load | Very low | High (title does not start) | all 27 NIDs exist at 6.72; 11 already proven by Stage A; but module version enforcement **not verified** |
| 5 | Link failure on a libc external (`mincore` candidate) | Low | Low (seconds to fix by adding a provider) | §6.4; maintainers record `gllinkprobe=pass` |
| 6 | Compatibility-revision mismatch (bundle built with `3140784`, docs pin `6922a7b`) | Certain | Low for C, Medium for C++ | §4; `wchar_t` width only matters if a struct crosses the boundary |
| 7 | Runtime ABI mismatch between `3140784` headers and `6922a7b` headers | Low if one revision is used consistently | Medium | `alltypes.h` change is source-visible |
| 8 | Memory pressure with Kodi resident | Medium | Medium | 1 GiB arena is taken up front and never returned; ladder drops to 128 MiB |
| 9 | GoldHEN-specific interference (debugging, plugin hooks) | Low | Medium | no evidence found either way — **Not verified** |
| 10 | Host-arm results mistaken for console results | Certain if forgotten | Medium | `--host-orbis` executes nothing; `wsi_orbis.c:63-142` are logging stubs |
| 11 | Wrong packaging (plain ELF as `eboot.bin`) | Low | High (silent launch failure) | `glrun.sh:167-176` |

---

## 10. Unresolved questions

1. Does the kernel on **this** console grant 1024 MiB to a homebrew process,
   and if not, which rung does it grant? (The driver logs it.)
2. What is `sceKernelGetDirectMemorySize()` on a GoldHEN-launched title at
   6.72? (No oracle found; the driver prints it.)
3. Does `sceGnmSubmitCommandBuffers` succeed and does the EOP fence ever
   signal at 6.72? (Stage D says no with its current state; `glrun` says
   whether Mesa's state changes that.)
4. Does the loader enforce module/library **version** matching for
   `libSceGnmDriver` 1.1 and `libSceVideoOut` 0.0? (Not documented.)
5. Is `mincore` actually required by the link? (`libc.a`'s member is empty.)
6. Does `3140784` produce the same `liborbis-compat.a` symbol set as the
   manifest promises when rebuilt with a modern clang? (Rebuilding is out of
   scope here.)
7. Does `6922a7b`'s `wchar_t` change alter any struct that crosses the
   Mesa/Gallium ABI? (Source-visible answer needed before mixing revisions.)
8. Does GoldHEN 2.4b16.5 change any of the above? (No evidence found.)

---

## 11. Recommendation

**CONDITIONAL GO** for V1 — build the unmodified `glrun` and run it once at
6.72.

Conditions:

1. Build `orbis-compat` at **`3140784`**, the revision the bundle was built
   against, and use its `include/` for the link. Do not mix in `6922a7b`
   headers.
2. Use the OpenOrbis SDK the manifest names (`v0.5.4`) and the porting kit
   for `orbis-tls.ld`.
3. Link exactly as `glrun.sh` does, including `--whole-archive` on the ICD.
4. Run with `MESA_LOG_LEVEL=info`, ladder unset, `ORBIS_ARENA_BUS` unset,
   and read four lines first: direct memory pool size, the arena rung, the
   scan-out path, and the fence.
5. Package with KodiPS4's recipe (`libc.prx`, `libSceFios2.prx`,
   `right.sprx`, `param.sfo`), not with the missing `make-pkg.sh`.
6. Treat any console freeze as a memory refusal, not a driver bug: retry with
   `ORBIS_ARENA_MIB=256` before concluding anything.

Why GO: the API surface is proven present at 6.72, the NID scheme is
verified, 11 of 27 imports are already field-proven, no new dependency on a
missing system module exists, and the build needs no Nix.

Why CONDITIONAL: nothing in this report executes GPU work on the console.
The three failure modes that matter — memory refusal, submit policy, fence
completion — are hardware facts.

---

## 12. References

Mesa-PS4 at `1a59cc147b54e3970814b37313e2f27357672e9d`:

- [`src/amd/common/ac_orbis_drm.c#L3114`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/ac_orbis_drm.c#L3114) — arena rationale and the freeze note
- [`…ac_orbis_drm.c#L3131`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/ac_orbis_drm.c#L3131) — the ladder
- [`…ac_orbis_drm.c#L3682`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/ac_orbis_drm.c#L3682) — 32 MiB private slice
- [`…ac_orbis_drm.c#L5100`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/ac_orbis_drm.c#L5100) — allocation loop
- [`…ac_orbis_drm.c#L5140`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/ac_orbis_drm.c#L5140) — bus selection
- [`…ac_orbis_drm.c#L9916`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/ac_orbis_drm.c#L9916) — `ORBIS_INIT_HW_STATE`
- [`src/vulkan/wsi/wsi_orbis.c#L63`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/vulkan/wsi/wsi_orbis.c#L63) — host stubs
- [`…wsi_orbis.c#L893`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/vulkan/wsi/wsi_orbis.c#L893) — `sceVideoOutSubmitFlip`
- [`build-support/orbis/tools/glrun.sh#L158`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/build-support/orbis/tools/glrun.sh#L158) — link line
- [`build-support/orbis/tools/glrun.c#L1`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/build-support/orbis/tools/glrun.c#L1) — what the probe proves

`orbis-compat`:

- [`3140784` build.sh](https://github.com/orbis-ports/orbis-compat/blob/314078413251644820955bd09335836ad19f88bd/build.sh) and [`6922a7b` build.sh](https://github.com/orbis-ports/orbis-compat/blob/6922a7b6f4291a28edd239f1a4db50ed7aa00359/build.sh)
- [`alltypes.h` wchar_t block](https://github.com/orbis-ports/orbis-compat/blob/6922a7b6f4291a28edd239f1a4db50ed7aa00359/include/bits/alltypes.h)

Firmware exports (`idc/ps4libdoc`, branch `6.72`, commit `8533ec3`):

- [`libSceGnmDriver.sprx.json`](https://github.com/idc/ps4libdoc/blob/8533ec31614196413cadeae02ec0f3ba37f9e910/system/common/lib/libSceGnmDriver.sprx.json)
- [`libSceVideoOut.sprx.json`](https://github.com/idc/ps4libdoc/blob/8533ec31614196413cadeae02ec0f3ba37f9e910/system/common/lib/libSceVideoOut.sprx.json)
- [`libkernel.sprx.json`](https://github.com/idc/ps4libdoc/blob/8533ec31614196413cadeae02ec0f3ba37f9e910/system/common/lib/libkernel.sprx.json)

Toolchain:

- `env/oo_ps4_toolchain/docs/MD/OELF Specification/PS4 ELF Specification - Dynlib Data.md` — NID generation and the import table
- `env/oo_ps4_toolchain/lib/libSceGnmDriver.so`, `libSceVideoOut.so`, `libkernel.so`, `libc.a` — stub symbols and C library

KodiPS4:

- [`app/Makefile`](https://github.com/donyila/KodiPS4/blob/776f221/app/Makefile) — link recipe and PKG contents
- [`docs/research/MESA_PS4_GPU_BACKEND_ANALYSIS.md`](MESA_PS4_GPU_BACKEND_ANALYSIS.md) — driver behaviour and the Stage D failure

Memory budget:

- PSDevWiki, *Console Information* — 2.5 GB system / 4.5 GB content / 1 GB flexible
- Digital Foundry / Eurogamer, July 2013 — 4.5 GB guaranteed to titles
