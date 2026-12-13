# Mesa-PS4 GPU Backend Analysis for KodiPS4

Deep technical investigation of `orbis-ports/mesa-ps4`, and what it means for KodiPS4 on a
PS4 Slim CUH-2116A (Liverpool, firmware 6.72, GoldHEN 2.4b16.5, OpenOrbis).

Research only. No KodiPS4 source, build script, stage, asset or package was changed.
No Mesa build was started. No Nix installation was started.

- **Report date:** 2026-12-13
- **Mesa revision inspected:** `1a59cc147b54e3970814b37313e2f27357672e9d` (branch `orbis`)
- **KodiPS4 reference:** branch `freebuff/75ba26ef615539573c3c7a6d`, commit `1fb2840`
- **Companion documents:** [15-mesa-ps4-feasibility-and-test-plan.md](../15-mesa-ps4-feasibility-and-test-plan.md),
  [16-ps4-graphics-research-and-mesa-build-findings.md](../16-ps4-graphics-research-and-mesa-build-findings.md),
  [JELLYFIN_PS4_SOFTWARE_RENDERING_ANALYSIS.md](JELLYFIN_PS4_SOFTWARE_RENDERING_ANALYSIS.md)

---

## 1. Executive summary

`orbis-ports/mesa-ps4` is a real, working Mesa fork. It is not a design document and not a stub.
It replaces the Linux DRM/amdgpu layer under RADV with a PS4 layer built on `sceKernelAllocateDirectMemory`,
`sceKernelMapDirectMemory`, `sceGnmSubmitCommandBuffers` and `sceVideoOut`. On top of that it supplies
zink, EGL and a VideoOut WSI, so the full chain

Kodi GLES -> EGL -> zink -> Vulkan loader -> RADV -> Orbis winsys/GNM -> Liverpool GPU -> VideoOut flip

exists in source and is link-complete in a published build bundle.

Findings, in the order the task asks them:

1. **Is it a credible path to real GPU acceleration?** Yes. It is the credible path. It is the only
   public Mesa port I found that runs on Orbis itself (no Linux, no dual boot), and it is already used
   as the graphics driver by
   several unrelated third-party PS4 ports (Skate 3 recomp, GTA IV recomp, an Eden/Switch emulator,
   a Wine runtime, OpenGothic, RetroArchV). Source, published build bundle and third-party use all agree.
2. **Does it support the base/Slim Liverpool GPU?** Yes. `CHIP_LIVERPOOL` and `CHIP_GLADIUS` are real
   families in this tree, and the identification path for Liverpool selects a Bonaire-compatible gfx7
   description. Independent reports from a PS4 Pro show the device string `AMD Liverpool (PS4) (RADV BONAIRE)`.
   The base console uses the same family via the same code path. It is **not tested by us**.
3. **Is the Zink/RADV path complete enough for Kodi?** Technically yes, with two caveats. The maintainer's
   commit `0552ea5` states GL 4.6 / GLES 3.2, and the in-tree `glcaps` probe exists to test that on
   the console; either way it is far above Kodi's GLES 2.0/3.0 requirement. The caveats are (a) EGL here is a custom
   "headless plus VideoOut flip" platform, not a windowing system, and (b) Kodi needs a new
   window-system/render glue to use it.
4. **Is there evidence it works on firmware 6.72?** No. There is no 6.72 evidence at all. The
   project's own download page says all its ports were tested on **11.00** and that other firmware
   "may work - nobody has checked". Third-party ports report 9.00, 9.60, 11.00, 12.02 and 12.50.
   6.72 is unverified, and one concrete 6.72 risk is named in section 11.
5. **Can its submission and synchronization implementation explain Stage D's failure?** It cannot
   prove the cause, but it narrows it sharply. Mesa's path differs from Stage D in five source-level
   ways, and three of them are strong candidates: Stage D's command buffer and label live in
   write-combined GARLIC memory and Stage D never calls `sceGnmFlushGarlic()` before submitting;
   Stage D appends one EOP event instead of Mesa's flush-then-write pair; Stage D never programs
   Sony's default hardware state block. The `0x00000009` value is Stage D's own sentinel, not a GNM error.
6. **Smallest independent test that settles it:** build the published Mesa bundle into one PS4 eboot
   that opens EGL, clears to a known colour, reads the centre pixel back, and flips each frame, then run
   it on **our** console at 6.72. That is exactly what the in-tree `glrun` probe does. Section 13 gives
   the staged plan.
7. **Should we investigate Mesa further before the CPU software-rendering POC?** Yes, but as a
   bounded spike, not as a parallel project. One console run of `glrun` at 6.72 answers the question
   that everything else depends on. The CPU renderer is the fallback whose cost we already know;
   the Mesa spike is cheap and its upside is the whole GUI on the real GPU.

---

## 2. Scope, revision and evidence labels

### 2.1 What was inspected

- `env/mesa-ps4`, cloned from `https://github.com/orbis-ports/mesa-ps4`, branch `orbis`,
  at `1a59cc147b54e3970814b37313e2f27357672e9d`.
- The published build bundle
  `orbis-mesa-1a59cc147b54.tar.gz` (15.8 MiB, downloaded and listed; not built).
- KodiPS4 `app/src/stage_gnm.c`, `app/src/stage_gpu.c`, `app/src/displayctx.c`,
  `app/src/memalloc.c`.
- Upstream Kodi `xbmc/windowing/X11/GLContextEGL.cpp` and `WinSystemX11GLESContext.cpp`
  (EGL config requirements), from the pinned Kodi checkout.

### 2.2 Evidence labels

| Label | Meaning |
|---|---|
| **Verified from source** | I read the code at the pinned revision and quote it. |
| **Documented by maintainers** | A statement in this repository's README, comments, commit message or release notes. |
| **Independently evidenced** | A third-party repository or site, not controlled by this port, reports the behaviour. |
| **Not verified** | No evidence found either way. |
| **Technical assessment** | My inference from the code. Not measured. |

Estimates are labelled as estimates. No test result in this document was produced by running anything
on a PS4, because this task is research only.

---

## 3. Repository and revision verification

### 3.1 Revision

| Item | Value | Label |
|---|---|---|
| Repository | `https://github.com/orbis-ports/mesa-ps4` | Verified |
| Default branch | `orbis` | Verified |
| HEAD | `1a59cc147b54e3970814b37313e2f27357672e9d` | Verified |
| Commit date | 2026-09-18 15:24:52 +0200 | Verified |
| Commit subject | `build(orbis): the link probes take the linker script from the kit` | Verified |
| Mesa version | `26.3.0-devel` (`VERSION`) | Verified |
| Tags | `orbis-mesa-1a59cc147b54` (latest), `orbis-mesa-4c934ebf9cda`, `orbis-mesa-a4fa6b57f8bd`, `orbis-mesa-16b12ca41c32`, `orbis-mesa-c42aa135f234` | Verified |
| Other branches | none besides `orbis` | Verified |
| Submodules | none (`.gitmodules` absent) | Verified |
| Files tracked | 12,877 | Verified |

All findings in this report come from `1a59cc1`. The one place where another revision appears is the
declared dependency pins of the published bundle, and those are named explicitly in section 10.

### 3.2 Recent history

The clone is shallow, so the visible range starts at `88428bb` (2026-08-25). The recent arc is:

```
1a59cc1 2026-09-18  build(orbis): the link probes take the linker script from the kit
d3dda8e 2026-09-18  feat(release): record the include/ fingerprint Mesa was built against
a7eedeb 2026-09-17  fix(orbis): build on macOS, and correct a batch table that had gone stale
79fab80 2026-09-15  orbis: build with zlib and the shader cache
b265b1f 2026-09-15  orbis: make the shader disk cache work on the console
16b12ca 2026-08-31  orbis: remove the internal-memory instrumentation
0552ea5 2026-08-31  orbis: tessellation works, and the port is GL 4.6 / ES 3.2
5db2def 2026-08-28  orbis: stop baking the build machine's path into the driver
c42aa13 2026-08-26  orbis: pin the SDK to v0.5.4, verified by content
9dc7a9a 2026-08-25  orbis: publish the build as one release tarball
88428bb 2026-08-25  orbis: add GLES1 to the product
```

Two commits matter for planning. `9dc7a9a` publishes the build as a single release tarball so
consumers download instead of rebuilding. `0552ea5` turns tessellation on and raises the advertised
API level. Both are usable today.

### 3.3 Repository structure

Orbis-specific files, all tracked (Verified):

| Path | Role |
|---|---|
| `src/amd/common/ac_orbis_drm.c` | 10,838 lines. The PS4 arm of `ac_linux_drm`: device queries, memory, BOs, VA, syncobjs, submission, fences. |
| `src/amd/common/orbis_tile_tables.h` | Generated tiling tables (by `tools/gen-tile-tables.py`). |
| `src/amd/vulkan/radv_orbis_winsys.c` | 118 lines. The device-query half of the winsys. |
| `src/vulkan/wsi/wsi_orbis.{c,h}` | 950/70 lines. Scan-out: `sceVideoOut` handle, buffer registration, flip, throttle. |
| `src/egl/drivers/dri2/platform_orbis.c` | 453 lines. EGL platform that loads zink and kopper with no DRM. |
| `src/util/orbis_api_probe.h` | API-boundary timing slots. |
| `build-support/orbis/` | Cross build script, README, and 19 probe programs. |
| `ps4/build.sh` | Thin doorway to `build-support/orbis/build.sh`. |

Build architecture: Meson. `meson.build:514` computes `with_platform_orbis` from `-Dplatforms=orbis`.
That switch does four things: it drops `winsys/amdgpu/*.c` (leaving its header), it compiles
`radv_orbis_winsys.c` and `wsi_orbis.c`, it compiles `platform_orbis.c`, and it makes `orbis` the
native EGL platform (`meson.build:620-626` puts `orbis` first in the platform list because a PS4 title
has nothing to pass to `eglGetDisplay` but `EGL_DEFAULT_DISPLAY`).

Public README of the build support: `build-support/orbis/README.md`.

### 3.4 Does the source match the README?

Yes, on every claim I could test.

| README claim | Check | Label |
|---|---|---|
| "The driver compiles in full for `x86_64-pc-freebsd12-elf` and links into a PS4 executable" | The release bundle exists and its manifest records `gllinkprobe=pass`. | Verified / Documented |
| "Batch 05 `ac_orbis_drm.c` - the `ac_drm_*` arm - landed" | The file is 10,838 lines and defines the functions RADV needs. | Verified |
| "Batch 06 `radv_orbis_winsys.c` - landed" | Called from `radv_physical_device.c:2863`. | Verified |
| "Batch 07 `wsi_orbis.c` over `sceVideoOut` - landed" | Real `sceVideoOutRegisterBuffers` / `SubmitFlip` under `__PS4__`; the empty ones are the host arm. | Verified |
| "Status table said `pending` until 2026-09-17" | That was a stale documentation line, corrected in `a7eedeb`. | Verified |

The README is unusually candid: it lists what is *not* re-applied (a VA guard page, `PA_SC_RASTER_CONFIG`,
`PA_CL_NANINF_CNTL`, the tile swizzle, Liverpool's dev entry), and it says the port's history documents
are kept in a separate repository. That candour is a reason to trust the file, not a weakness.

---

## 4. PS4 GPU architecture and RADV integration

### 4.1 Video decode is not included

Before anything else: `-Dvideo-codecs=` (empty) in the build (`build-support/orbis/build.sh:200`) and
no VCN/UVD queue is exposed (`ac_orbis_drm.c:6712-6760`). This stack gives you **graphics only**.
Hardware H.264/HEVC decode for Kodi remains a separate problem, exactly as section 8 of the task warns.

### 4.2 How the PS4 GPU is identified

Two layers answer this, and they disagree on purpose.

**Layer 1, the family.** `ac_gpu_info.c:787-800` switches on the PCI device id, not on the ASIC
revision. That is a deliberate departure from every other chip, because Liverpool is Kaveri-family
silicon and carving a revision sub-range out of Spooky's would misidentify retail APUs.
**Verified from source:**

```c
   switch (device_info->device_id) {
   case 0x9920:
   case 0x9922:
   case 0x9923:
      info->family = CHIP_LIVERPOOL;
      break;
   case 0x9924:
      info->family = CHIP_GLADIUS;   /* PS4 Pro, "Neo" */
      break;
```

`CHIP_LIVERPOOL` and `CHIP_GLADIUS` are real enum members (`amd_family.h:92-93`), and the LLVM target
name for both is `bonaire` (`amd_family.c:119-121`) because Sony's gfx7 parts have no LLVM target of
their own and the shader ISA matches.

**Layer 2, the query answer RADV consumes.** `orbis_query_dev_info` (`ac_orbis_drm.c:6105`) does not
report Liverpool. It reports `family = 120` (`FAMILY_CI`) with `external_rev = 21`, which addrlib maps
to `CHIP_BONAIRE`, and then rewrites `device_id = 0x9920` so layer 1 still sees Liverpool.
**Verified from source** (`ac_orbis_drm.c:6132-6145`), with the reason stated in the comment: Liverpool
is in no arm of `ac_identify_chip`, and `FAMILY_CI + rev 21` is what makes RADV say Bonaire, which is
what the project's reference `radeon_info` dump reports.

A second identity is available for A/B testing: `ORBIS_CHIP=kaveri` reports `FAMILY_KV` (125) with
`external_rev = 0x61`, the family and revision range the Linux `ps4-video-archlinux` stack uses. The
comment is explicit that this is an experiment, not a belief, and that the tiled-upload rungs are the
verification.

**Consequence to know before trusting numbers:** the topology fields are **not measured**. `num_cu_per_sh = 9`,
`num_shader_engines = 2` (default, `ORBIS_NUM_SE` overrides), `num_tcc_blocks = 8` (default,
`ORBIS_TCC_BLOCKS` overrides). The file labels them `UNCITED` and prints them as such at runtime. The
numbers match Sony's published 18 CU / 72 TMU / 32 ROP figure, which is a citation, not a measurement.
Occupancy numbers RADV derives from them are provisional. **Verified from source.**

There is also a known open defect recorded here: the GSVS ring needs exactly twice what
`32 * num_se` sizes, and the two explanations (this field should be 4, or the ring is per-SE) are
separated only by the `ORBIS_NUM_SE` knob. **Documented by maintainers.** Kodi's GUI does not use
geometry shaders, so this is a non-issue for us.

### 4.3 How Liverpool and Gladius are handled

Both share every code path. There is no Liverpool-only or Gladius-only branch in the submission,
memory or WSI code. The differences are the two family entries in `amd_family.c`, the device ids in
`ac_gpu_info.c`, and the `family == CHIP_LIVERPOOL || family == CHIP_GLADIUS` tests in `ac_gpu_info.c`
for the 256-offchip-buffer rule and the per-SE register interpretation.

Our console is Liverpool. That is the family the port has been developed against. **Technical assessment:**
the base console is the *better* supported of the two, because every third-party report I found runs on
either a base console or a Pro, and the maintainer's own reference dump is Bonaire.

### 4.4 How the Orbis winsys replaces the Linux DRM/amdgpu layer

Mesa's amdgpu winsys asks the kernel for `radeon_info` through exactly one function,
`radv_amdgpu_winsys_query_info()`. That function lives in `winsys/amdgpu/`, which `-Dplatforms=orbis`
drops from the build. `radv_orbis_winsys.c` exists to be its sibling. Its own header comment says the
important part: with the winsys gone, the thirteen `ac_drm_*` queries in `ac_orbis_drm.c` were dead
code until this file connected them.

The replacement is 118 lines. **Verified from source** (`radv_orbis_winsys.c:48-110`):

1. `ac_drm_device_initialize(-1, false, ...)`. The file descriptor is `-1` and stays `-1`, on purpose:
   there is no `/dev/dri`, and a syscall on `-1` fails loudly instead of acting on an unrelated
   descriptor.
2. `ac_query_gpu_info(-1, dev, &info->base, false, ...)` with `require_pci_bus_info = false`, because
   there is no PCI bus on this machine to describe.
3. Two clamps copied from amdgpu that are not about DRM: one submitted IB for the video IP types, and
   the SDMA/compute ring counts clamped to a local `ORBIS_MAX_RINGS_PER_TYPE = 8`.
4. `info->syncobj_sync_type = vk_drm_syncobj_get_type_from_provider(ac_drm_device_get_sync_provider(dev))`.
   This is the clever line. On Linux this is `vk_drm_syncobj_get_type(fd)`, which builds fences, binary
   semaphores and timeline emulation on DRM syncobj ioctls. The provider-based variant takes a
   `util_sync_provider` instead, and Intel's anv and freedreno's virtio backend already use it that way.
   So the whole `vk_sync` layer comes for free, and only five counter operations need writing underneath.
5. `ac_drm_device_deinitialize(dev)` on the success path too, which the first version forgot.

`ac_orbis_drm.c` itself is a **drop-in replacement for `ac_linux_drm.c`**, not a patch:
`ac_linux_drm.h` declares 59 functions, 54 exist on gfx7, 48 are referenced by this build, and this
file defines them (`ac_orbis_drm.c:13-18`). It reports DRM interface **3.54.0** because
`ac_gpu_info.c` asserts major 3, requires minor >= 54, and would start claiming queries the port
refuses at 55 and 59. **Verified from source** (`ac_orbis_drm.c:5916-5931`).

### 4.5 How GPU command buffers are submitted

The whole submission path is `ac_drm_cs_submit_raw2` (`ac_orbis_drm.c:9299`), called by
`radv_amdgpu_cs.c` exactly as on Linux. It takes the kernel's raw ABI structures, so the arm has to
implement amdgpu's *semantics* on top of Sony's call, not swap one call for another.

Order of operations, **verified from source**:

1. Take a submission ticket from `orbis_submit_seq_no`, then take `orbis_submit_lock` (one submit at a
   time; the fence command buffer and the label are shared).
2. Walk the chunk array. Count IB chunks, add one for the arm's own fence command buffer, and refuse
   loudly if the count exceeds `ORBIS_MAX_IBS_PER_SUBMIT` (16) — a refusal that returns the ticket, so
   the label and the counter stay in step.
3. Resolve `SYNCOBJ_IN` waits **on the CPU** before submitting. A wait on a syncobj whose GPU work is
   already ordered is satisfied; the arm blocks for the rest. The comment calls this a real limitation,
   not a shortcut.
4. `__builtin_ia32_sfence()` — drain CPU store buffers, because the command stream was just written by
   the CPU (`ac_orbis_drm.c:9743`).
5. Choose a staging slot: `(seq - 1) % ORBIS_FENCE_CB_SLOTS` (16 slots, 2 MiB each). If the slot's
   previous owner has not retired, wait for it, bounded, under the lock. On timeout, hand the ticket
   back and fail with `-ETIME` rather than hold the lock forever.
6. **Flatten.** RADV hands the arm a *linked list* of command buffers: each chunk can end in
   `IT_INDIRECT_BUFFER` with the CHAIN bit, and the target can end in another one. CHAIN means control
   *transfers* and does not return, so anything appended after the first chain — including this arm's
   fence — is unreachable. `orbis_build_flat` copies the whole list into the staging buffer, dropping
   chain packets and splicing their targets in place, recursively, with a depth cap of 4096.
   A measured Gothic frame was 155,046 dwords linked out of seventeen or more command buffers.
7. Optionally prepend `sceGnmDrawInitDefaultHardwareState` (env-gated, not default).
8. Append two end-of-pipe events (`orbis_emit_eop`, `ac_orbis_drm.c:1272`):
   a **dummy** write to a scratch target with no interrupt, then the **real** write to the label with
   `ORBIS_EOP_DST_SEL_MC | (ORBIS_EOP_INT_SEL << 24) | ORBIS_EOP_DATA_SEL_32BIT`. The first drains
   `TCL1_ACTION_EN | TC_ACTION_EN`; the second raises the interrupt that says the ticket is done.
   Two EOPs, not one, so the second write is trustworthy (`ac_orbis_drm.c:10048-10055`).
9. Pad to the IB size alignment the driver itself reports (`orbis_pad_ib`), then present the flattened
   stream as **one** DCB entry.
10. `sceGnmFlushGarlic()` (`ac_orbis_drm.c:10339`), then
    `sceGnmSubmitCommandBuffers(n_dcb, dcb, dcb_bytes, NULL, NULL)` (`:10342`).
11. On failure, log `0x%08x` and return the ticket. On success, do **not** call
    `sceGnmSubmitDone()` — see 4.9.
12. Record where the stream is (hung-stream ring), and return the sequence number.

### 4.6 How command queues are managed

There is **one ring**. `ac_drm_query_hw_ip_count` answers 1 for `AMDGPU_HW_IP_GFX` and refuses every
other type (`ac_orbis_drm.c:6712`). `ac_drm_query_hw_ip_info` refuses `AMDGPU_HW_IP_COMPUTE` with a
named decision: Sony's compute queues go through `sceGnmMapComputeQueue` and `sceGnmDingDong`, "a
different door from the DCB/CCB submit this port will use", and Vulkan permits one queue family that
serves graphics and compute (`ac_orbis_drm.c:6723-6745`). **Verified from source.**

Consequences: RADV advertises a single queue family. No async compute, no separate transfer queue, no
queue priorities. `ac_drm_cs_ctx_create2` refuses every priority except NORMAL, and the comment explains
why: RADV probes each priority by creating a context and then advertises what succeeded, so saying yes
to all four made the driver claim REALTIME on a console with one submission path
(`ac_orbis_drm.c:9197-9245`). A dEQP test found it. A context here is an index in a 16-entry table,
not a kernel object.

For Kodi this is fine. Kodi's renderer uses one GL context and one queue.

### 4.7 How GPU memory is allocated, mapped and synchronized

The console has no separate VRAM and no GPU page table. CPU and GPU share one address space, which
makes this platform *simpler* than a PC here. The layer splits into three calls, and the split is
load-bearing (**verified from source**, `ac_orbis_drm.c:6977-6985`):

```
ac_drm_bo_alloc      reserves PHYSICAL memory and nothing else   -> arena bytes
ac_drm_bo_va_op_raw  maps a range of it AT THE ADDRESS RADV CHOSE -> sceKernelMapDirectMemory(MAP_FIXED)
ac_drm_bo_cpu_map    hands back the address that mapping produced
```

1. **One arena per process.** `orbis_arena_setup` (`:5054`) allocates a single direct-memory carve-out
   with `sceKernelAllocateDirectMemory` (`:5146`) and maps it once with `sceKernelMapDirectMemory`
   (`:5162`). The ladder is 1 GiB, 512 MiB, 256 MiB, 128 MiB (`:3131`); `ORBIS_ARENA_MIB` overrides
   it. 32 MiB of the arena is reserved for the arm itself: one page of labels plus 16 x 2 MiB staging
   slots (`ORBIS_ARENA_PRIVATE`, `:3682`).
2. **Buffer objects are arena offsets.** `orbis_backing_alloc` does nothing on the console: the arena is
   already allocated and mapped, so a BO's pages are whichever bytes the VA allocator hands out
   (`:7013`). On the host the same code uses a memfd, so the same ordering and failure modes run on a
   laptop.
3. **VA allocation is a range allocator** over the arena (`ac_drm_va_range_alloc`, `:8289`). The
   reported window is derived from where the kernel actually put the arena (`orbis_va_base >> 32`),
   because the kernel placed it at `0x200400000` on hardware and reporting 0 made RADV's first shader
   arena unallocatable.
4. **Mapping is `sceKernelMapDirectMemory` with `MAP_FIXED`** at the address RADV chose. RADV marks an
   IB read-only with `RADEON_FLAG_READ_ONLY`; that is a *GPU* permission on amdgpu, and here there is one
   mapping, so honouring it made the command stream read-only for its own writer and caused a SIGSEGV.
   The mapping is therefore always writable and the GPU-side intent is not enforced. The comment says
   this is a real loss, not a shrug (`:7045-7060`).
5. **Synchronization** is the label, not a memory barrier per se. Default arena memory is
   `ORBIS_KERNEL_WB_ONION`: cached and coherent for both processors. `ORBIS_ARENA_BUS` can switch to
   `wc-garlic` or `wb-garlic`, and the comment states plainly that neither is safe yet because
   coherence becomes the driver's problem. **Verified from source** (`:5121-5145`).

### 4.8 Are Onion and Garlic explicit?

Yes, and more explicitly than in most ports.

| Use | Bus | Where | Label |
|---|---|---|---|
| Driver arena (all BOs, the fence label, staging buffers) | `ORBIS_KERNEL_WB_ONION` default | `ac_orbis_drm.c:5131-5145` | Verified |
| Arena, experimental | `ORBIS_ARENA_BUS=wc-garlic` / `wb-garlic` | same, with "not safe yet" | Verified |
| VideoOut scan-out buffers (fallback path) | `ORBIS_KERNEL_WC_GARLIC` | `wsi_orbis.c:299-303` | Verified |

The scan-out decision is stated as a measurement, not a preference: "no oracle in this project says
video-out accepts ONION; the fork allocates its scan-out buffers from Garlic and reaches a display".
The fast path — registering the swapchain's *own* images, which live in the ONION arena — is attempted
first, and whether `sceVideoOut` accepts them is exactly what the `glrun` log line reports.

### 4.9 How GPU completion is detected

The GPU writes a 32-bit ticket into `orbis_fence_label` with an end-of-pipe event. The CPU polls it.

- The label lives at the start of the arena's private slice (`ac_orbis_drm.c:5375`).
- `ac_drm_cs_query_fence_status` (`:10651`) compares with a **signed delta**, not `>=`, because the
  label is 32 bits and the sequence number is 64; comparing truncated values directly makes submission
  four billion look finished before submission one.
- A wait that has not completed is polled with `sceKernelUsleep(50)` in `orbis_poll_pause` (`:257`).
  The comment records a real finding: `nanosleep` behind `os_time_sleep` does not return on this
  console, and Sony's `sceKernelUsleep` does.
- `sceGnmSubmitDone()` is **not called**. This is a named experiment, not an oversight
   (`ac_orbis_drm.c:10397-10406`). Sony's header describes the call as "tell the driver that all command
  buffers were submitted *for this frame*". Under RADV one `vkQueueSubmit` is not a frame. Three submits
  with no flip measured 0 ms, 557 ms and then no return at all. So the call is skipped and
  `sceGnmAreSubmitsAllowed()` is read for the log only. The stated failure mode is bounded and
  readable: if unprocessed work then never completes, the fence poll reports a timeout.
- The syncobj provider above the label (`:5573-5890`) makes `vkWaitForFences`, `vkWaitSemaphores` and
  the timeline emulation all resolve to that same label, so RADV's waiting works without DRM syncobj.

### 4.10 Which PS4 system libraries and GNM APIs are required

Only three headers are included, in two files (`ac_orbis_drm.c:48-49`, `wsi_orbis.c:32-34`):
`orbis/GnmDriver.h`, `orbis/libkernel.h`, `orbis/VideoOut.h`.

| API | Used for | Call site |
|---|---|---|
| `sceKernelGetDirectMemorySize` | pool size for the arena ladder | `:5043` |
| `sceKernelAllocateDirectMemory` | the arena, plus GARLIC scan-out buffers | `:5146`, `wsi_orbis.c:299` |
| `sceKernelMapDirectMemory` | arena map, per-BO `MAP_FIXED` map, GARLIC map | `:5162`, `:7259`, `wsi_orbis.c` |
| `sceKernelReleaseDirectMemory` | teardown, garlic restore | `:7183` |
| `sceKernelMprotect` | take access away from freed VA ranges | `:7430` |
| `sceKernelVirtualQuery` | ask the kernel what is mapped instead of faulting to find out | `:3698` |
| `sceKernelUsleep` | every poll yield | `:257` |
| `sceGnmFlushGarlic` | before every submit | `:10339` |
| `sceGnmSubmitCommandBuffers` | the submit | `:10342` |
| `sceGnmAreSubmitsAllowed` | logged, not acted on | `:10419` |
| `sceGnmDrawInitDefaultHardwareState` | env-gated stream prefix (`ORBIS_INIT_HW_STATE=1`) | `:9926` |
| `sceGnmGetTheTessellationFactorRingBufferBaseAddress` | diagnostic probe | `:3738` |
| `sceGnmGetNumTcaUnits`, `sceGnmSetVsShader`, `sceGnmSetHsShader`, `sceGnmSetLsShader`, `sceGnmDrawInitToDefaultContextState`, `sceGnmGetOffChipTessellationBufferSize` | diagnostic probes only | `:3822-3985` |
| `sceVideoOutOpen` / `Close` | scan-out handle | `wsi_orbis.c:287` |
| `sceVideoOutSetBufferAttribute` / `RegisterBuffers` | register linear A8B8G8R8_SRGB buffers | `wsi_orbis.c:332-341` |
| `sceVideoOutSetFlipRate` | 60 Hz | `wsi_orbis.c:349` |
| `sceVideoOutGetFlipStatus` | pending-flip throttle | `wsi_orbis.c:393` |
| `sceVideoOutSubmitFlip` | present | `wsi_orbis.c:893` |

Note what is **not** used: no `sceGnmMapComputeQueue`, no `sceGnmDingDong`, no `sceGnmAddEqEvent`,
no `sceGnmSubmitDone`, no VideoOut event queue. Completion is polling, not an event.

### 4.11 Data flow

```mermaid
flowchart TD
  A["Kodi / title<br/>EGL + GLES calls"] --> B["libEGL.a<br/>platform_orbis.c"]
  B --> C["zink<br/>gallium"]
  C --> D["Vulkan loader shim<br/>orbis-compat"]
  D --> E["libvulkan_radeon.a<br/>RADV"]
  E --> F["ac_orbis_drm.c<br/>device, BOs, submit, fences"]
  F --> G["sceGnmSubmitCommandBuffers<br/>libSceGnmDriver"]
  G --> H["Liverpool GPU<br/>GFX7 / Bonaire codes"]
  E --> I["wsi_orbis.c<br/>VK_EXT_headless_surface"]
  I --> J["sceVideoOutRegisterBuffers<br/>+ SubmitFlip"]
  J --> K["Scan-out / TV"]
  H -.->|EOP write| L["orbis_fence_label<br/>WB_ONION arena"]
  L -.->|polled by| F
```

---

## 5. GPU submission and synchronization analysis

### 5.1 The exact path, with which code runs where

| Stage | Console (`__PS4__`) | Host (`--host-orbis`) |
|---|---|---|
| Message pump | real | none |
| `ac_drm_device_initialize` | `orbis_arena_setup()` + sync provider | sync provider only |
| BO backing | arena offset | memfd bump allocator |
| VA map | `sceKernelMapDirectMemory(MAP_FIXED)` | `mmap(MAP_FIXED)` on the memfd |
| submit | flatten, EOP pair, `sceGnmFlushGarlic`, `sceGnmSubmitCommandBuffers` | decodes chunks, builds the same flattened stream, **executes nothing**, sets the label on the CPU |
| fence | GPU-written label, polled | CPU-written label |
| present | `sceVideoOutSubmitFlip` | stub returns 0, shows nothing |

The host arm is a deliberate lie, and it says so on every submission: "host arm, nothing is executed".
Its `sceGnmSubmitDone` and `sceGnmAreSubmitsAllowed` are one-line stubs (`wsi_orbis.c:141-142`), and its
`sceVideoOutSubmitFlip` returns 0. **Verified from source.** This is the trap the task warns about: a
host run that logs "flip -> 0x00000000" proves nothing about the console.

Three compile switches decide this. Do not conflate them:

| Macro | Set for | Meaning |
|---|---|---|
| `__PS4__` | console only | "Sony's calls are real" |
| `HAVE_ORBIS_PLATFORM` | console **and** the host-orbis ICD | "the Orbis winsys is the platform" |
| `MESA_SYSTEM_HAS_KMS_DRM` | 0 in both | "there is no DRM", the predicate Mesa already had for `_WIN32` |

For KodiPS4 the practical consequence is: the laptop dev loop can tell you that RADV *builds* the right
streams and that your EGL wiring is plausible. It cannot tell you that the GPU will run them.

### 5.2 Fences and semaphores

- **Binary semaphores and fences**: one `orbis_sync` slot per handle, with either a CPU-set `value` or a
  `gpu_seq` compared against the label (`orbis_sync_reached`, `:5606`).
- **Timeline semaphores**: emulated by the shared `vk_drm_syncobj` layer on top of that provider. The
  winsys advertises `has_timeline_syncobj = provider->timeline_wait != NULL`. On real GFX11 silicon the
  maintainer says the emulation was validated on a laptop; on the console it is the same code.
- **`sync_file` import/export**: refused. `ac_orbis_drm.c:10745` explains that radv's own
  export/accumulate/import trio uses these for internal ordering, so if a submit ever dies there the fix
  is to give the winsys an equivalent over the label page.
- **Cross-process sharing**: refused. There is one homebrew process and no dma-buf.
- **Timeline wait granularity**: 50 microseconds, from `sceKernelUsleep`.

### 5.3 Cache coherency and barriers

Three mechanisms, all in the submit path:

1. `__builtin_ia32_sfence()` before the Sony call, so the CPU's writes to the (write-combined or cached)
   command stream are visible.
2. `sceGnmFlushGarlic()` immediately before `sceGnmSubmitCommandBuffers`, with the reason cited from the
   reference implementation's own probe: `GnmDevice` does exactly this.
3. The EOP pair: the dummy write carries `TCL1_ACTION_EN | TC_ACTION_EN`, which flushes the L1 and L2
   texture caches before the label write, so a reader that sees the label also sees the pixels.

There is **no** explicit cache maintenance for `wb-garlic` mode, and the driver says so.

### 5.4 What this tells us about "first submit works, later ones do not"

The file records one solved bug with exactly that signature. The dummy EOP's selector dword had an
event type OR'd into it, so `0x14 | 0x2` became a **wild address** `0x16_00400040` instead of
`0x2_00400040`. Submit #1's real EOP still landed and the label reached 1; the dummy's write then
faulted the GPU. Result: **every submission after the first was accepted and never ran**, with no error
returned by the Sony call. Six hypotheses died on that symptom.

Three lessons transfer directly to our Stage D work:

1. An EOP selector or address error produces exactly "accepted, never executed", and the only symptom is
   a label that does not move.
2. The flattened stream must be dumped as bytes and walked packet by packet. `ORBIS_DUMP_SUBMIT=<n>`
   exists for that, and the comment states the rule: "dump the bytes before the third hypothesis".
3. A label value that stays at its initial CPU-written value means the *event never executed*, not that
   the API returned an error.

---

## 6. The EGL / GLES / Zink / Vulkan stack

### 6.1 What is actually built

`-Dvulkan-drivers=amd -Dgallium-drivers=zink -Dopengl=true -Dgles1=enabled -Dgles2=enabled
-Degl=enabled -Dglx=disabled -Dgbm=disabled -Dglvnd=disabled -Dllvm=disabled`
(`build-support/orbis/build.sh:196-203`). **Verified from source.**

So: RADV (Vulkan), zink (the only gallium driver), EGL, GLES1 and GLES2/3 entry points, ACO shader
compiler only (no LLVM), no desktop GL, no GBM, no dma-buf. `-Dvideo-codecs=` empty.

### 6.2 EGL initialization

`dri2_initialize_orbis` (`platform_orbis.c:398`) does the following, **verified from source**:

1. `fd_render_gpu = fd_display_gpu = -1`. There is no node to open and exactly one driver.
2. `driver_name = "zink"`, then `dri2_detect_swrast_kopper`. If kopper is disabled by
   `LIBGL_KOPPER_DISABLE`, initialization **fails cleanly** — "there is no second path to fall back to
   here - no swrast, no llvmpipe, nothing".
3. Create the screen, set up the (software-labelled) EGLDevice, `dri2_setup_screen`.
4. Add configs: **only** `PIPE_FORMAT_RGBA8888_UNORM` and `_SRGB`, **only** single-sample, **only**
   window+pbuffer (`platform_orbis.c:62-64, 445`). BGRA configs are deliberately absent, not
   deprioritised, because the scan-out format is a hardcoded `A8B8G8R8_SRGB` and nothing downstream
   validates the swapchain format. A B-first config produces a red/blue-swapped picture silently.
5. Swap interval is pinned at 1 by `dri2_setup_screen`; `eglSwapInterval(0)` returns `EGL_TRUE` and
   changes nothing. The code logs that once, at `platform_orbis.c:251`.

Window surfaces are **real**: `orbis_kopper_set_surface_create_info` fills a
`VkHeadlessSurfaceCreateInfoEXT` (`:122`) when the surface type is `EGL_WINDOW_BIT`, so kopper creates
a `VK_EXT_headless_surface` and `is_window` becomes true. A pbuffer keeps the `sType` at zero and stays
a pbuffer.

The native window token is **ignored but must be non-zero**: `_eglCreateWindowSurfaceCommon` rejects
`NULL` with `EGL_BAD_NATIVE_WINDOW` before the platform sees it. Convention is `(EGLNativeWindowType)1`.

Screen size: 1920x1080 default, `ORBIS_EGL_MODE=WxH` overrides (`:81-95`). There is no mode query,
because the VideoOut handle belongs to the WSI and does not exist yet at EGL init time.

### 6.3 Presentation and swapchain

`eglSwapBuffers` -> `kopperSwapBuffers` -> `vkQueuePresentKHR` -> `wsi_orbis_scanout_present`
-> `sceVideoOutSubmitFlip`. The chain is traced in the file comment, and each link exists.

`wsi_orbis_scanout_create(width, height, count, addrs, pitch_px)` (`wsi_orbis.c:268`):

1. `sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, NULL)` (`:287`).
2. If the caller passes `addrs` (the swapchain's own images), register those directly — present becomes
   a flip and nothing is copied. Otherwise allocate GARLIC buffers of its own and copy one frame per
   flip. `wsi_orbis_scanout_reserve` tells the swapchain the smallest image count that can work.
3. `sceVideoOutSetBufferAttribute(A8B8G8R8_SRGB, LINEAR, 16:9, w, h, pitch)` then
   `sceVideoOutRegisterBuffers` (`:332-341`).
4. `sceVideoOutSetFlipRate(60Hz)`; failure is a warning, not fatal.

Present waits for a flip slot first: at most `count - 1 - reserve` flips outstanding, bounded at two
seconds, with `sceKernelUsleep(500)` between polls (`:418-470`). Then it copies row by row (pitch may
differ from width) and calls `sceVideoOutSubmitFlip(handle, index, ORBIS_VIDEO_OUT_FLIP_VSYNC, ++flips)`
(`:893`).

Teardown drains pending flips before freeing buffers, because a flipped buffer is still on screen
(`:918-940`).

### 6.4 Is the intended chain confirmed?

| Link | Confirmed from source? |
|---|---|
| GLES entry points exist (`libGLESv2.a`, `libGLESv1_CM.a`) | Yes, in the release bundle |
| EGL dispatches to zink via dri2 | Yes, `platform_orbis.c:410` |
| zink needs a Vulkan driver and resolves it without dlopen | Yes, documented in `glrun.sh` |
| RADV is that driver, `libvulkan_radeon.a` | Yes |
| RADV reaches the GPU only through `ac_orbis_drm.c` | Yes, `radv_orbis_winsys.c` + the ac_drm arm |
| Presentation goes through `wsi_orbis` and VideoOut | Yes |
| GPU completion is the EOP label | Yes |

**One deviation from the task's assumed architecture, and it matters:**
`VK_EXT_headless_surface` is used as the *transport* for the swapchain, not a PS4-specific WSI
extension. `wsi_orbis` hangs off `wsi_common_headless.c` because that extension already exists and RADV
already advertises it, so the swapchain bookkeeping is Mesa's and only the flip is Sony's. This is a
legitimate design, but it means a Kodi EGL integration must tolerate a headless surface whose
"window" has no size source other than the EGL surface.

### 6.5 GPU-to-CPU readback

`glReadPixels` goes through zink to `vkCmdCopyImageToBuffer` plus a wait; the wait lands in
`orbis_sync_wait`, which polls the label. `ac_drm_bo_wait_for_idle` (`:8194`) is the direct BO-idle
entry point. On the console the arena is CPU-mapped, so the copy target is simply memory the CPU can
read afterwards.

Practical warning from the port's own comments: reading back from the **GARLIC** scan-out buffer is an
order of magnitude slower than reading the ONION arena image, so any diagnostic must read the source,
not the destination.

---

## 7. Analysis of the `glrun` test

### 7.1 What it does

`build-support/orbis/tools/glrun.c` (239 lines), **verified from source**:

1. `ps4_app_init("glrun", "gl-first-frame")`, then `eglGetDisplay(EGL_DEFAULT_DISPLAY)`,
   `eglInitialize`, and prints `EGL_VENDOR`, `EGL_VERSION`, `EGL_CLIENT_APIS`.
2. `eglChooseConfig` with the smallest possible request: `EGL_WINDOW_BIT`, `EGL_OPENGL_ES2_BIT`,
   RGB 8/8/8, no alpha, no depth, no stencil. Prints the chosen config id and RGBA sizes.
3. `eglCreateWindowSurface(dpy, cfg, (EGLNativeWindowType)1, NULL)`, queries width/height.
4. `eglBindAPI(EGL_OPENGL_ES_API)`, `eglCreateContext` with `EGL_CONTEXT_CLIENT_VERSION = 2`,
   `eglMakeCurrent`.
5. Prints `GL_VENDOR`, `GL_RENDERER`, `GL_VERSION`, `GL_SHADING_LANGUAGE_VERSION`. `GL_RENDERER` is the
   line to read: it should name zink over RADV over Liverpool.
6. For 60 frames: `glClearColor` to one of six distinct non-black colours, `glClear`, **`glFinish()`**,
   then `glReadPixels(sw/2, sh/2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px)` and compare. Prints
   `MATCH`/`MISMATCH`, plus a specific note if red and blue are exchanged (the B-first hypothesis).
7. `eglSwapBuffers` each frame, counting failures.
8. Verdict: `OK - OpenGL renders and presents` if all frames matched and no swap failed.
9. Full EGL teardown, then `ps4_idle_forever`.

### 7.2 What it proves

- EGL initializes on the console, with a real driver behind it, not a stub.
- A GLES2 context is created and made current.
- The full chain compiles and **executes** a clear, and the result is visible to the CPU through the
  readback. That means the GPU ran the clear and its writeback completed.
- `glFinish` returns, so the fence path works at least once per frame under a stall.
- 60 frames are attempted, each with a clear, a finish and a readback: this is not a single-submit test.
- `eglSwapBuffers` returned success 60 times, which means `sceVideoOutSubmitFlip` returned 0 60 times.

### 7.3 What it does NOT prove

- **That anything appeared on the television.** The readback happens *before* the swap, and nothing
  inspects the screen. The verdict string says "and presents"; the program cannot know that. A person
  must look at the TV.
- **Sustained GPU load.** A clear is the cheapest possible draw. No shader runs, no vertex fetch, no
  texture sampling, no depth, no blending. This is the same gap as KodiPS4 Stage D: a green checkpoint
  is not a rendered frame.
- **GPU/CPU synchronization under contention.** One outstanding frame at a time, no buffer recycling, no
  multi-threaded submission.
- **Which presentation path was taken.** The `wsi_orbis` log line decides between zero-copy (swapchain
  images registered) and the GARLIC copy fallback. The program prints it only at info log level.
- **Any Kodi-scale workload.** Not tile-based deferred rendering, not two render targets, not stencil,
  not FBOs, not 1080p at 60 Hz with real content.

**Technical assessment:** `glrun` is a good first-light probe and a poor performance or robustness test.
For us, the important output is not the verdict line; it is `GL_RENDERER` plus the `wsi_orbis` scan-out
line plus the copy timing.

---

## 8. Evidence for real PS4 execution

### 8.1 What the repository itself claims

`build-support/orbis/README.md:36` states: "the standing proof is that OpenGothic presents frames and
RetroArch presents frames from dozens of cores". Console measurements appear in the source comments:
a stall warning at submission #1306 and 7074 submissions in 242 s during a world load
(`ac_orbis_drm.c:10429`), 45–60 fps with tessellation on (`radv_physical_device.c:1087`), and 15 fps
here versus 30 fps on a native GNM backend for the same OpenGothic scene (`ac_orbis_drm.c:5126-5127`).
**Documented by maintainers.**

The repository contains **no** logs, screenshots, videos, test reports or release binaries of another
application. It contains the probes and the build support. The maintainer's fuller records live in a
separate repository, `orbis-ports/ps4-mesa-docs`, which is still maintainer-authored.

### 8.2 What is independently evidenced

This is where the claim becomes strong, because these are other people's projects with their own
release notes and their own test consoles:

| Project | What it reports | Firmware | Label |
|---|---|---|---|
| `OnlyMoisties/skate3-ps4` | Skate 3 statically recompiled, "graphics going through Vulkan (Mesa RADV for PS4) straight to VideoOut", whole game playable, ~60 fps standing still, 30–40 in busy scenes, AIO pkg | 9.00, GoldHEN | Independently evidenced |
| `plastikman/gta4-ps4` | GTA IV recompiled, "drawn with Mesa's RADV Vulkan driver on the PS4's GPU", 20–25 fps driving, public pre-release pkg | 9.60, GoldHEN, PS4 Pro | Independently evidenced |
| `alechurri/nx-on-orbis` | Eden/Switch emulator on the same driver: boots, plays races at 13–16 fps, red and blue swapped; "Vulkan 1.3, 197 extensions" | 12.02, GoldHEN, PS4 Pro | Independently evidenced |
| `jl-casella/OrbisDesk` | `vk-probe` reports device `AMD Liverpool (PS4) (RADV BONAIRE)`, Vulkan 1.3.335, device id `0x9920`, one queue family with one queue; `vkCmdFillBuffer` + fence wait verified by CPU readback | 12.50, PS4 Pro | Independently evidenced |
| `plastikman/orbis-win` | Wine on RADV; eleven titles played on one build; documents fixes in `ac_orbis_drm.c` and `wsi_orbis.c` (`ac_orbis_frame_boundary`, arena extension) | PS4 Pro; firmware not stated in the summary I read | Independently evidenced |
| `prx0.com` (the port project's own distribution site) | RetroArchV (114 cores), Sonic 3 A.I.R., OpenGothic released as PKGs, "all draw through the same graphics stack" | **11.00**, GoldHEN 2.4b18.10 | Documented by maintainers |

This is the kind of evidence the task asks for and usually does not find: multiple unrelated parties,
each with a shipped package, running full applications through this driver on real consoles. The
OrbisDesk probe is the most useful single data point, because it is a *probe*, it names the exact
device string and Vulkan version, and it proves GPU execution with a readback rather than a flip.

Note also what it independently confirms: `RADV BONAIRE` — the identity choice of section 4.2 is
visible to applications, and it works.

### 8.3 What is not evidenced

- **No report at firmware 6.72.** Not one. The port's own site says 11.00 only, and adds: "Other
  firmware and other jailbreak builds may work - nobody has checked, and a report either way is useful."
- **No Kodi-scale workload.** Every report is a game or emulator with its own engine. None has Kodi's
  renderer, its shader set, its texture upload pattern or its dirty-region update rate.
- **No sustained 1080p60 GUI measurement** for anything like a media player.
- The `nx-on-orbis` red/blue swap is a warning that the format assumption in `platform_orbis.c` is real
  in practice, not theoretical. That project drives Vulkan directly, so it also shows what happens when
  an application picks a B-first swapchain format.

---

## 9. Comparison with KodiPS4 Stage C and Stage D

KodiPS4 links (branch `freebuff/75ba26ef615539573c3c7a6d`):

- [`app/src/stage_gnm.c`](https://github.com/donyila/KodiPS4/blob/freebuff/75ba26ef615539573c3c7a6d/app/src/stage_gnm.c)
- [`app/src/stage_gpu.c`](https://github.com/donyila/KodiPS4/blob/freebuff/75ba26ef615539573c3c7a6d/app/src/stage_gpu.c)
- [`app/src/displayctx.c`](https://github.com/donyila/KodiPS4/blob/freebuff/75ba26ef615539573c3c7a6d/app/src/displayctx.c)

### 9.1 What KodiPS4 already does

**Main / Stage B**: VideoOut open, direct-memory allocate and map (type 3, `WC_GARLIC`), buffer
registration (`PIXEL_FORMAT 0x80000000`, `TILING_MODE 1`), CPU-drawn frames, `sceVideoOutSubmitFlip`
plus flip-status/equeue wait. This works on the actual console at 6.72.

**Stage C**: loads `libScePigletv2VSH`, calls `scePigletSetConfigurationVSH`, then `eglGetDisplay`,
`eglInitialize`, `eglBindAPI`, `eglChooseConfig`, `eglCreateWindowSurface`, `eglCreateContext`,
`eglMakeCurrent`. EGL initialization succeeds on the console. `stage_gpu.c:16-19` lists exactly this
sequence. Actual shader drawing is not confirmed.

**Stage D**: native GNM, one triangle, checkpoints 1-11.

### 9.2 Stage C is a different EGL, and that matters

Stage C uses Sony's **Piglet**, the proprietary PS4 OpenGL ES implementation, distributed as
`libScePigletv2VSH` and loaded at runtime. Mesa's `platform_orbis.c`
does not use Piglet at all: it loads **zink**, and presentation goes through
`VK_EXT_headless_surface` and `wsi_orbis`.

**They are fundamentally different approaches, not two configurations of one.** Stage C's success proves
that the console's EGL *concept* works and that our VideoOut/EGL/threading setup is sane. It proves
nothing about Mesa and cannot be reused except as a reference for the call order. Conversely, Mesa needs
no Piglet module, no runtime SELF loading and no Sony shader compiler — which removes several failure
modes from Stage C's list.

### 9.3 Stage D versus Mesa, line by line

| Aspect | Stage D (`stage_gnm.c`) | Mesa (`ac_orbis_drm.c`) | Consequence |
|---|---|---|---|
| Memory for command stream, RT, label | `memalloc_init(..., WC_GARLIC)` → `sceKernelAllocateDirectMemory(..., 3, ...)` (write-combined) | arena in `WB_ONION`, cached and coherent | **Strong candidate** |
| Flush before submit | **none** | `__builtin_ia32_sfence()` then `sceGnmFlushGarlic()` | **Strong candidate** |
| Sony default state | not programmed | `sceGnmDrawInitDefaultHardwareState` available, env-gated | Candidate |
| EOP events | 1 (`GNM_CACHE_FLUSH_TS`, `GNM_DATA_SEL_SEND_DATA64`, value 1) | 2: cache-flushing dummy, then the label with interrupt | Candidate |
| Label sentinel | CPU writes `*label = 9` before submit; success is `*label == 1` | label starts at 0; success is label reaching `seq` | Explains `0x9` |
| Wait | 5 s bounded spin on a GARLIC word | poll of a WB_ONION word with `sceKernelUsleep(50)` | Related |
| Submit shape | one DCB entry, `*dcbaddr = cmdbuf.beginptr`, size in bytes | flattened copy into an aligned staging IB, one DCB entry | Comparable |
| `sceGnmSubmitDone` | called after the flip | **not called** (named experiment) | Not the difference |
| VideoOut registration | unregister CPU buffers, then register the GNM RT | WSI registers swapchain images or GARLIC buffers at swapchain creation | Ordering risk |
| Ring | one | one | Same |
| Present | flip + equeue wait | flip + pending-flip throttle | Comparable |

### 9.4 The `0x00000009` value is not a GNM error

**Verified from source** (`stage_gnm.c:405, 412-428`):

```c
    *label = 9;
    src = sceGnmSubmitCommandBuffers(...);        /* checkpoint 9, rc = src */
    ...
    idx = ck_begin("10. GPU completion/synchronization");
    ...
    int syncok = (!timedout && *label == 1);
    ck_end(idx, syncok, timedout ? (int32_t)*label : 0);
```

The reported `[FAIL] 10. GPU completion/synchronization 0x00000009` is the checkpoint's **return
code**, and on the timeout path that return code is the current label. 9 is the sentinel the CPU wrote
before submitting. So the console is saying: *the GPU never wrote the end-of-pipe value 1, and the word
still holds what the CPU put there.* Checkpoint 9 (`sceGnmSubmitCommandBuffers`) itself succeeded,
because a non-zero return there would have exited before checkpoint 10.

This is an important correction to any earlier reading of that line as an API error code. There is no
GNM status 9 in the log.

### 9.5 Can Mesa's implementation explain the Stage D failure?

It cannot prove it, and this report does not claim it does. But it produces a short, testable list, in
order of how much the source supports each item:

1. **Write-combined memory without a flush (most likely).** Stage D's command buffer, render target and
   label are all in `ORBIS_KERNEL_WC_GARLIC`. The CPU's writes sit in combining buffers until something
   drains them. Mesa calls `sfence` and `sceGnmFlushGarlic()` on every submit, and the driver's own
   comment says write-combining "needs a store fence before the GPU reads what the CPU wrote"
   (`ac_orbis_drm.c:5139-5141`). If the CP read a partially drained stream, the expected result is
   exactly what we see: no
   fault we can see, no EOP write, label unchanged. **This is a one-line change to test.**
2. **One EOP instead of two.** Mesa's dummy write is not decoration: it carries `TCL1_ACTION_EN |
   TC_ACTION_EN` and exists so the second write is trustworthy. Stage D's single
   `GNM_CACHE_FLUSH_TS`/`DATA_SEL_64` write may be correct on its own, but it is a different
   construction with no independent confirmation on this hardware.
3. **No Sony default hardware state.** Mesa's comment states the contract in Sony's own vocabulary:
   `sceGnmDrawInitDefaultHardwareState` and `sceGnmDrawInitToDefaultContextState` are not helpers,
   they are the contract for what a GNM command buffer begins with. Stage D builds its stream from
   OpenGNM's clear utility and its own setup calls. One register in that block makes this more than
   hygiene: it sets `GRBM_GFX_INDEX = 0xe0000000`, full broadcast across shader engines, arrays and
   instances. If Sony leaves that register aimed at one engine, every later register write lands on
   half the GPU (`ac_orbis_drm.c:9895-9910`). The port offers the block as an opt-in prefix
   (`ORBIS_INIT_HW_STATE=1`) because it is 256 dwords of somebody else's values; it is the first knob
   I would try in a Stage D re-test after the GARLIC flush.
4. **A wild-address class bug in the EOP selector.** This is the failure Mesa actually hit: a selector
   dword with the wrong bits produced a write to `0x16_00400040`, submit #1 still completed, and every
   later submission was accepted and never ran. Stage D's `gnmDrawCmdEventWriteEop(&cmdbuf,
   GNM_CACHE_FLUSH_TS, (uint64_t)label, GNM_DATA_SEL_SEND_DATA64, 1)` comes from OpenGNM, whose selector
   construction I **cannot** inspect here (the OpenGNM tree is not in this workspace). So the selector
   is unverified, not suspicious. It should be dumped and compared with Mesa's `orbis_emit_eop`.
5. **Presentation ordering.** Stage D registers the GNM render target with VideoOut *after* the GPU work
   and before the flip. Mesa registers at swapchain creation, and its WSI keeps the display's buffers
   separate from the driver's. A tiled 1080p render target registered as a scan-out buffer is a
   different contract from linear registered buffers, and Stage D also unregisters the CPU buffers
   first. Not a completion problem, but the next failure would have been here.

**What Mesa does prove about the GPU**: GPU completion by end-of-pipe label write works on Liverpool.
The mechanism Stage D is trying to use is the right one, and this driver uses it thousands of times per
session in other applications.

### 9.6 Would Mesa's winsys "provide the missing functionality"?

Literally: yes, but it is not droppable into Stage D. Mesa's winsys is not a GNM helper library. It is
the whole of RADV's kernel interface: device queries, VM, BOs, syncobjs, submission, fences. Using it
means using RADV. You cannot take "just the submit path" without taking the driver.

For KodiPS4 that is acceptable, because the goal is a GL RenderSystem, not a GNM demo. But it does mean
Stage D and Mesa are alternative routes, not layers of one route.

### 9.7 Components that would have to be replaced, adapted, or added

| Component | Status |
|---|---|
| Mesa + zink + RADV + Orbis winsys | Take as-is, prebuilt bundle available |
| EGL platform (`platform_orbis.c`) | Take as-is |
| VideoOut WSI (`wsi_orbis.c`) | Take as-is |
| `orbis-compat` (libc/pthread shims, Vulkan loader shim) | Required; must match the bundle's pinned commit |
| OpenOrbis SDK v0.5.4 | Required |
| Kodi windowing: a `CWinSystem` for Orbis | **New**, small: EGL init, dummy native window token, size from config, no input yet |
| Kodi render system | **Existing GLES renderer**, no change expected (technically) |
| Kodi video decode | **New / out of scope**; no hardware decoder in this stack |
| Packaging: eboot + PKG, authid, direct-memory budget | **New** |

---

## 10. Kodi integration feasibility

### 10.1 What Kodi requires from EGL/GLES

From the pinned Kodi checkout, `xbmc/windowing/X11/WinSystemX11GLESContext.cpp:248-260`, Kodi asks for:

```c
EGL_RED_SIZE 8, EGL_GREEN_SIZE 8, EGL_BLUE_SIZE 8, EGL_ALPHA_SIZE 8,
EGL_BUFFER_SIZE 32, EGL_DEPTH_SIZE 24,
EGL_STENCIL_SIZE 8 (then 0), EGL_RENDERABLE_TYPE EGL_OPENGL_ES2_BIT
```

and `GLContextEGL.cpp:375-392` rejects a config with depth < 16, and requires stencil 8 only for desktop
GL. Kodi then creates a window surface from a native window handle, makes a GLES2 context current,
loads its shaders from `system/shaders/GLES/2.0/` and compiles them at runtime.

**Technical assessment of the fit:**

| Requirement | Orbis EGL | Fit |
|---|---|---|
| RGBA8, buffer 32 | Only RGBA8888 UNORM/SRGB configs exist | Good |
| Depth 24 | Not excluded by `platform_orbis.c`; comes from zink's config list | Unverified; may need a request tweak on our side |
| Stencil 8 (optional) | Same | Unverified |
| `EGL_OPENGL_ES2_BIT` | Yes | Good |
| Non-null native window token, ignored | Yes, `(EGLNativeWindowType)1` | Good, needs a Kodi glue change |
| `eglSwapInterval(0)` honoured | **No**, pinned at 1, returns true | Acceptable; 60 Hz cap |
| Window resize | Not supported; size comes from the EGL surface | Fine for a fixed 1080p GUI |
| GLES 2.0 | zink reports GL 4.6 / ES 3.2 | Good |
| FBOs, stencil, blending | zink provides; liverpool gfx7 supports | Expected good, unmeasured |
| Shader compile at runtime | ACO, no LLVM | Good; first-run compile cost to measure |
| Multisample | Deliberately absent from the config list | Fine; Kodi GUI does not need it |

The one structural piece of work is a Kodi windowing backend. Kodi has no "windowless EGL" window
system; every existing one (`X11`, `Gbm`, `Wayland`, `Win32`, Android and so on) carries platform
assumptions. A new `WinSystemOrbis` would be a few hundred lines: create the EGL display, choose a
config, create a window surface with the dummy token, create the GLES context, report 1920x1080, and
call `eglSwapBuffers` from the render loop. That is materially less work than writing a renderer.

### 10.2 Approach A: Mesa GPU rendering

`Kodi GLES -> EGL -> zink -> RADV -> Orbis winsys/GNM -> Liverpool -> VideoOut`

Advantages:

- The whole Kodi GUI runs on the real GPU. Text, textures, blending, shaders and animations are Kodi's
  own code paths, unmodified.
- GLES 3.2 means Kodi's modern renderer path is available, including its shader pipeline.
- All rendering work stays in Kodi's existing code. The project's maintenance burden is Mesa plus a
  window system, not a renderer.
- It is already proven on real consoles by unrelated projects, several with shipped PKGs.
- Hardware video decode remains separate, but the GUI cost disappears, so the CPU is free for decode.

Limitations and risks:

- Firmware 6.72 is unverified. This is the largest single risk.
- A ~36 MB ICD plus ~43 MB gallium and ~6 MB EGL are linked statically. Expect an eboot in the tens of
  megabytes. Published ports are 51–64 MB PKGs, so this is normal for the platform.
- One arena of 1 GiB, allocated from direct memory. On a console where the app also wants memory for
  Kodi itself, the arena ladder (down to 128 MiB) and `ORBIS_ARENA_MIB` are the levers. Kodi's texture
  cache is the pressure point.
- The GUI would be vsync-locked at 60 Hz with no way to run unthrottled.
- A Mesa fork is a dependency that needs pinning. The release bundle makes that cheap.
- No hardware decode. Kodi's playback path still needs a separate plan.

Complexity estimate (estimate, not measured): a first light build is **days**, because the bundle
removes the Mesa build. A Kodi GUI build is **weeks**, dominated by the window system, packaging, memory
budget and shader-compile stalls, not by driver work.

### 10.3 Approach B: CPU software renderer

`Kodi GUI -> new CPU rasterizer -> framebuffer -> VideoOut`

Advantages:

- Fully under our control; no external driver, no firmware risk beyond APIs we already use (Stage B).
- Small: no 80 MB of graphics libraries.
- Deterministic; easy to debug; no shader compilation, no GPU faults.
- Already analysed in depth in the JellyFin report, with a concrete architecture (Strategy C).

Limitations and risks:

- A new renderer for Kodi's GUI: text, textures, blending, clipping, scaling, colour conversion.
- Performance on the Jaguar CPU at 1080p is the central risk. Dirty regions are mandatory, and Kodi's
  skin animations will stress them.
- Kodi's GUI is not the only consumer; video playback overlays, OSD and subtitles share the surface.
- Long-term divergence from Kodi upstream.

### 10.4 Comparison

| Criterion | A: Mesa GPU | B: CPU software |
|---|---|---|
| Visual fidelity / features | Full Kodi renderer | Subset, reimplemented |
| Effort to first pixel | Days (bundle) | Weeks |
| Effort to usable Kodi GUI | Weeks | Weeks to months |
| Performance ceiling | GPU-bound, 1080p60 plausible | CPU-bound, risky at 1080p |
| Firmware risk | 6.72 unverified | Low (APIs already proven) |
| External dependencies | Mesa fork, orbis-compat, SDK | SDK only |
| Debuggability | Hard (GPU faults, fences) | Easy |
| Upstream Kodi fit | Native GLES path | Fork |
| Video decode | Separate problem | Separate problem |

**Technical assessment:** A is the better end state and the cheaper first experiment. B is the safer
fallback and the better fit if 6.72 turns out to be a blocker. They are not mutually exclusive: the
VideoOut presenter work B needs is also what A needs for its fallback copy path, and Stage B already
has most of it.

Successful GPU GUI rendering does **not** imply hardware video decoding. The built driver has
`-Dvideo-codecs=` and exposes no VCN queues. Kodi's decode would need either a software decoder (which
the Jaguar can do for some formats at some resolutions) or a separate PS4 decoder integration that does
not exist in this tree.

---

## 11. Firmware 6.72 compatibility

### 11.1 Confirmed facts

| Fact | Basis | Label |
|---|---|---|
| OpenOrbis v0.5.4 applications run on our console at 6.72 (Main, Stage B, Stage C) | Our own stages | Verified (project) |
| VideoOut open/register/flip and direct-memory allocate/map work at 6.72 | Stage B | Verified (project) |
| Piglet EGL initialization works at 6.72 | Stage C | Verified (project) |
| `sceGnmSubmitCommandBuffers` returns 0 at 6.72 | Stage D checkpoint 9 passed | Verified (project) |
| GPU completion by EOP did not happen at 6.72 in Stage D's construction | Stage D checkpoint 10 | Verified (project) |
| The Mesa port's own build documentation names no firmware version | search of the driver sources and `build-support/orbis/`: no `6.72`, no `5.05`, no `9.00`, no firmware table | Verified |
| The port's own site tested 11.00 only and says other firmware is unchecked | prx0.com | Documented |
| Third-party ports report 9.00, 9.60, 11.00, 12.02, 12.50 | Their READMEs | Independently evidenced |
| No report exists at 6.72 | searches found none | Not verified |

### 11.2 Required APIs and their 6.72 status

The console build imports from `libSceGnmDriver`, `libSceVideoOut` and `libkernel` only. All of the
calls in section 4.10 are long-standing entry points present in the OpenOrbis headers, not exotic ones
(**technical assessment**). Stage D already proves `sceGnmSubmitCommandBuffers` and the VideoOut calls
resolve and execute at 6.72.

Two 6.72-specific risks remain, and they are real:

1. **Import resolution, not behaviour.** The link is `--whole-archive` on the ICD, so *every* member is
   pulled in, and every Sony symbol referenced anywhere in the driver lands in the import table —
   including diagnostic-only entry points (`sceGnmGetNumTcaUnits`, `sceGnmSetHsShader`,
   `sceGnmGetOffChipTessellationBufferSize`, `sceGnmDrawInitToDefaultContextState`,
   `sceGnmGetTheTessellationFactorRingBufferBaseAddress`). If any of those exports is absent from
   6.72's `libSceGnmDriver`, the module can fail to load before `main`. I have no 6.72 export database
   here, so I cannot check it. **Not verified.** This is the first thing a console run tells you.
2. **GoldHEN coverage.** Our stages already run on 6.72 under GoldHEN 2.4b16.5. Mesa needs nothing
   from GoldHEN that Stage B does not already use (direct memory, VideoOut, GNM). The one thing it uses
   more heavily is direct memory *size* (1 GiB arena) and `sceKernelVirtualQuery`/`mprotect`. **Technical
   assessment:** low risk, but unmeasured.

### 11.3 Compatibility questions still unanswered

- Does the eboot load at 6.72 with the whole-archive import set above?
- Does `sceGnmFlushGarlic` behave the same at 6.72? Stage D never calls it; that is precisely the
  untested function.
- Is the EOP write-to-label interrupt (`ORBIS_EOP_INT_SEL = 2`) accepted at 6.72?
- Does `sceVideoOutRegisterBuffers` accept the swapchain's own ONION images at 6.72, or does the GARLIC
  copy fallback get used?
- Does the 1 GiB arena request succeed at 6.72, or does the ladder fall to 512/256/128 MiB?
- Does RADV work correctly on 6.72 with the `radeon_info` the arm fabricates? The kernel validates none
  of it: `ac_orbis_drm.c` answers the `ac_drm_*` queries itself, so a wrong answer cannot be caught by
  the kernel and only shows up as a rendering fault.

**No claim of 6.72 compatibility is made in this report.** The fact that the project runs on other
firmwares is not evidence for ours.

---

## 12. Build and deployment requirements

### 12.1 You may not need to build Mesa

`9dc7a9a` publishes each release as one tarball, and the maintainer's stated intent is that consumers
download instead of rebuilding. I downloaded `orbis-mesa-1a59cc147b54.tar.gz` (15.8 MiB) and listed it.
Contents, **verified**:

```
orbis-mesa-1a59cc147b54/
  manifest.txt
  include/                       # GLES2/GLES3 headers, KHR, etc.
  build-orbis/subprojects/zlib-1.3.1/libz.a                    135,780 B
  build-orbis/src/mesa/glapi/es2api/libGLESv2.a                160,916 B
  build-orbis/src/mesa/glapi/es1api/libGLESv1_CM.a              70,802 B
  build-orbis/src/amd/vulkan/libvulkan_radeon.a             36,395,132 B
  build-orbis/src/gallium/targets/dri/libgallium-26.3.0-devel.a  43,017,746 B
  build-orbis/src/egl/libEGL.a                               5,802,086 B
```

`manifest.txt` records exactly what it was built from, **verified**:

```
mesa-commit=1a59cc147b54e3970814b37313e2f27357672e9d
mesa-version=26.3.0-devel
orbis-compat-commit=314078413251644820955bd09335836ad19f88bd
orbis-compat-include-sha256=d1e059d5...
openorbis-sdk-tag=v0.5.4
gllinkprobe=pass
built=2026-09-18T13:33:59Z
```

**Revision conflict to resolve before any integration.** Document 16 records `orbis-compat`
`6922a7b6f4291a28edd239f1a4db50ed7aa00359` and `orbis-porting-kit` `213b0c38...` as the pins for a
**source build**. The published bundle was built against `orbis-compat` **3140784**. Those are different
revisions. A consumer of the bundle must use `3140784` (or whatever the next bundle declares), not the
doc-16 pin. Do not mix them. The manifest exists precisely to make this checkable, and its
`[orbis-compat-imports]` section lists every symbol the archives need from the overlay.

### 12.2 If you do build it

| Requirement | Detail | Label |
|---|---|---|
| Compiler | clang with `--target=x86_64-pc-freebsd12-elf` | Verified |
| Toolchain | OpenOrbis v0.5.4 at `$OO_PS4_TOOLCHAIN` or `~/.local/opt/openorbis`; `link.x` must exist | Verified |
| Build deps | `nix develop nixpkgs#mesa`; `build.sh` **refuses** without `nix` on PATH | Verified |
| Overlay | `orbis-compat` with `include/bits/alltypes.h` and `build/liborbis-compat.a` | Verified |
| Kit | `orbis-porting-kit` with `cmake/orbis.ini.in` (Meson cross template) and `cmake/orbis-tls.ld` | Verified |
| Meson options | `-Dplatforms=orbis -Dvulkan-drivers=amd -Dgallium-drivers=zink -Dopengl=true -Dgles1=enabled -Dgles2=enabled -Degl=enabled -Dglx=disabled -Dgbm=disabled -Dglvnd=disabled -Dllvm=disabled -Dvideo-codecs= -Ddefault_library=static` | Verified |
| Outputs | `libEGL.a`, `libGLESv2.a`, `libGLESv1_CM.a`, `libgallium-*.a`, `libvulkan_radeon.a` | Verified |
| Gates | `tools/linkprobe.sh` (Vulkan), `tools/gllinkprobe.sh` (GL) | Verified |
| Host loop | `build.sh --host-orbis` produces a laptop ICD, which executes nothing | Verified |

The build script documents three ways the host leaks into a cross build, each of which produced a
*silently successful* configure: `PKG_CONFIG_PATH` overriding the cross file; Meson's CMake fallback
finding nix's host libraries; and `-nostdlib` not removing the default library search paths. It also
wipes `build-orbis` when the cross file's hash changes, because Meson caches dependency lookups. This is
the most useful operational knowledge in the repository.

### 12.3 Linking an application

`glrun.sh:140-165` is the reference link line. The parts that are not optional:

- `--start-group` around EGL, GLESv2, GLESv1_CM, libgallium and the ICD, because they reference each
  other in both directions.
- `--whole-archive` on `libvulkan_radeon.a`. Without it, Mesa's weak-reference dispatch tables resolve
  to NULL and the binary launches and jumps to address zero.
- `--allow-multiple-definition`, because libgallium carries its own copy of parts of the Vulkan runtime.
- `-lorbis-compat -lc -lkernel -lc++ -lSceNet -lSceGnmDriver -lSceVideoOut`.
- `create-fself` to turn the ELF into a fake-signed SELF with `--paid 0x3800000000000011`, because a
  plain ELF named `eboot.bin` installs and then fails to launch with no log line at all.

### 12.4 Deployment and runtime dependencies

- Everything is static. There is no `.so` to ship and no loader path to configure. This port has no
  dynamic-module variant; consumers link the archives.
- The only runtime modules are Sony's (`libSceGnmDriver`, `libSceVideoOut`, `libkernel`), plus
  `libSceNet` only for the logging channel.
- Package creation is **not** in this repository (the link probe points at
  `scripts/ps4/make-pkg.sh`, which lives outside it). KodiPS4 already has its own PKG path from Stage D.
- Packaging is a known minefield. `alechurri/nx-on-orbis` reports that the orbis-ports default layout
  (same `paid` value, default authinfo, no `sce_module/`) did not start on a 12.02 Pro, and that a
  Piglet-style package started but gave only 768 MiB of direct memory — not enough for this driver.
  **Independently evidenced**, one console, not our firmware, but directly relevant to our 1 GiB arena.

### 12.5 Integration complexity estimate

| Task | Estimate |
|---|---|
| Consume bundle, link a `glrun`-shaped probe, package, run at 6.72 | hours to 2 days |
| Add a Kodi `WinSystemOrbis` + build Kodi for Orbis | 1–2 weeks |
| Memory budget tuning (arena size vs Kodi caches) | days, iterative |
| Shader-compile stall mitigation | days |
| Hardware video decode | separate project |

These are estimates, not measurements.

---

## 13. Final assessment

### 13.1 The seven questions

1. **Credible path to real PS4 GPU acceleration?** **Yes.** Source-complete, link-complete, published,
   and used by at least five unrelated projects with shipped or documented builds. This is not a
   prototype.
2. **Does it support base/Slim Liverpool?** **Yes.** `CHIP_LIVERPOOL` is a real family, the device-id
   path selects it, and the driver reports `RADV BONAIRE` for it. Independently observed on a Pro at
   12.50 (`AMD Liverpool (PS4) (RADV BONAIRE)`, device id `0x9920`). Not observed on our console.
3. **Is Zink/RADV complete enough for Kodi?** **Yes, technically.** GL 4.6 / ES 3.2. The gaps are EGL's
   lack of a window system (needs a small Kodi platform backend), no multisample configs, and a vsync
   pin at 60 Hz.
4. **Evidence for 6.72?** **None.** The project's own documentation and build files name no firmware;
   its download site says the ports were tested on 11.00 only and that other firmware is unchecked.
   Third parties report 9.00–12.50. 6.72 must be tested.
5. **Could its GNM submission/synchronization resolve Stage D?** It cannot be proven from source, but it
   supplies the strongest hypothesis: write-combined memory with no `sceGnmFlushGarlic`/`sfence` before
   submit, plus a single-EOP construction and no Sony default state. It also supplies a proven
   failure mode with Stage D's exact symptom (a wild-address EOP selector making every submit after the
   first execute nothing).
6. **Smallest independent test?** One eboot built from the release bundle that runs `glrun`'s sequence —
   EGL init, GLES2 context, `GL_RENDERER`, clear, `glFinish`, centre-pixel readback, swap — on **our**
   console at 6.72, with `MESA_LOG_LEVEL=info` so the `wsi_orbis` scan-out line is visible.
7. **Investigate Mesa further before the CPU POC?** **Yes — as one bounded spike.** One console run
   decides it. If the probe passes, Mesa is the right foundation for the Kodi GUI and the CPU renderer
   becomes unnecessary. If it fails, the failure mode tells us whether it is firmware (import/load),
   memory (arena), or GPU execution (fence), and the CPU renderer proceeds with better information.

### 13.2 Ranked unknowns

| Rank | Unknown | Why it matters | How to settle it |
|---|---|---|---|
| 1 | Does the driver load and execute at **6.72**? | Everything else depends on it | One console run of the probe |
| 2 | Does the eboot's whole-archive import set resolve at 6.72? | A missing NID kills it before `main` | Same run: the load error and `klog` are the evidence |
| 3 | Does the EOP label interrupt work at 6.72? | That is GPU completion | Same run: `glFinish` + readback |
| 4 | Does `sceVideoOut` accept the swapchain's own images at 6.72? | Zero-copy vs a per-frame 8 MB copy | The `scan-out up - ...` log line |
| 5 | Does a 1 GiB arena fit beside Kodi's own memory? | Otherwise the ladder shrinks and RADV runs out of VA | Arena log line + Kodi's memory use |
| 6 | Kodi EGL config with depth 24 / stencil 8 | Kodi may refuse the config | Add a config query to the probe |
| 7 | Frame time for Kodi's GUI at 1080p | Usability | Measure after Kodi links |
| 8 | Shader compile stalls on first skin load | Perceived speed | Measure after Kodi links |

### 13.3 Proposed minimal staged validation plan

No implementation is authorised by this document. This is the plan to authorise.

**V0 — Paper checks (no console, hours).**
Confirm the bundle's `orbis-compat` pin and the SDK tag. Confirm the import list against the 6.72
export list if one can be obtained. Decide the packaging layout and `paid`/authid. No code.

**V1 — First light on our console (1 eboot, 1 run).**
Build the in-tree `glrun` (unmodified) against the release bundle with our toolchain, package it with
our existing Stage D recipe, run it at 6.72 with `MESA_LOG_LEVEL=info`.
Read, in this order: (a) does it load at all, (b) `GL_RENDERER`, (c) the `wsi_orbis` scan-out line,
(d) `RESULT: N matched`, (e) does the TV show the colour cycle.
This single run answers unknowns 1–4.

**V2 — Deepen the probe (1 eboot).**
Extend the probe, not Kodi: create the EGL config Kodi asks for (RGBA8, depth 24, stencil 8 then 0);
draw a textured, blended quad with a Kodi-shaped GLES2 shader; allocate a 1 GiB arena explicitly; report
frame time over 600 frames; read back a 64x64 block, not one pixel.
This answers unknowns 5–7 partially.

**V3 — Kodi links (no GUI claim).**
Build Kodi for Orbis with a new `WinSystemOrbis`, link the same bundle, and get `CApplication` to
create a GLES context and clear the screen. No video, no skin, no input.

**V4 — Kodi GUI.**
Enable the skin, measure dirty-region update cost, then decide about the CPU renderer.

**Fallback trigger.** If V1 fails to load, or fails to complete a fence at 6.72 after one diagnostic
iteration, stop and proceed with the CPU software-rendering POC. Record the failure verbatim.

### 13.4 What not to do

- Do not attempt to graft Mesa's submit path into Stage D. They are alternative routes.
- Do not treat a host-orbis (`--host-orbis`) run as evidence. It executes nothing and sets the fence
  label on the CPU.
- Do not read `[FAIL] 10 ... 0x00000009` as a GNM error again.
- Do not assume GPU GUI implies video decode.
- Do not mix the doc-16 `orbis-compat` pin with the bundle's pin.

---

## 14. Risks and unresolved questions

### 14.1 Risks, with severity

| Risk | Severity | Mitigation |
|---|---|---|
| Unverified at 6.72 | High | V1 run before any integration |
| Import resolution failure at load | High | Same run; check `klog` |
| Memory pressure (1 GiB arena + Kodi) | Medium | `ORBIS_ARENA_MIB`, arena ladder, Kodi cache tuning |
| Packaging/authid layout rejects the eboot | Medium | Reuse Stage D's known-good packaging; see nx-on-orbis note |
| Kodi EGL config rejected (depth/stencil) | Medium | Relax Kodi's request; probe it in V2 |
| Red/blue swap if a B-first format is chosen | Medium | Stay on RGBA8888; the EGL platform already enforces it |
| Per-frame 8 MB copy if zero-copy is refused | Medium | Measure the copy line; 1080p copy is ~8 MB/frame |
| Frame pacing pinned at 60 Hz | Low | Accept; Kodi's default is vsync anyway |
| Mesa fork divergence / rebase pain | Low | Pin the bundle; no upstreaming intended |
| No hardware video decode | High (for Kodi as a product) | Separate project; not solved here |
| GS-ring / tessellation defects | Low for us | Kodi GUI does not tessellate |

### 14.2 Unresolved questions

1. Which 6.72 exports exist for the diagnostic GNM entry points the whole-archive link imports?
2. Does `sceGnmFlushGarlic` behave identically at 6.72?
3. Does the `ORBIS_EOP_INT_SEL = 2` interrupt reach the CPU at 6.72?
4. Does `sceVideoOutRegisterBuffers` accept ONION swapchain images at 6.72?
5. What is the real direct-memory budget for a homebrew app at 6.72 under GoldHEN 2.4b16.5?
6. What frame time does Kodi's GUI achieve at 1080p through this stack? (No measurement exists anywhere.)
7. What is the first-run shader compile cost for Kodi's GLES2 shader set on this CPU?
8. Does Kodi's GLES renderer need any change at all beyond a window-system backend? (Assessment: no,
   but only a link will prove it.)

---

## 15. References

All Mesa links are pinned to `1a59cc147b54e3970814b37313e2f27357672e9d`.

### 15.1 Mesa-PS4 source

- Repository: <https://github.com/orbis-ports/mesa-ps4/tree/1a59cc147b54e3970814b37313e2f27357672e9d>
- Build and status README:
  [`build-support/orbis/README.md`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/build-support/orbis/README.md)
- Build script:
  [`build-support/orbis/build.sh`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/build-support/orbis/build.sh)
- Device-query winsys:
  [`radv_orbis_winsys.c`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/vulkan/radv_orbis_winsys.c)
- The ac_drm arm:
  [`ac_orbis_drm.c`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/ac_orbis_drm.c)
  (device queries `#L6105`; arena `#L5054`; garlic `#L7107`; BO alloc `#L7634`; VA map `#L7259`;
  sync provider `#L5573`; GPU seq `#L9133`; fence status `#L10651`; flush and submit `#L10339-L10342`)
- Submission entry:
  [`ac_drm_cs_submit_raw2`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/ac_orbis_drm.c#L9299)
- EOP builder:
  [`orbis_emit_eop`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/ac_orbis_drm.c#L1272)
- EGL platform:
  [`platform_orbis.c`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/egl/drivers/dri2/platform_orbis.c)
- VideoOut WSI:
  [`wsi_orbis.c`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/vulkan/wsi/wsi_orbis.c),
  [`wsi_orbis.h`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/vulkan/wsi/wsi_orbis.h)
- GL probe:
  [`tools/glrun.c`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/build-support/orbis/tools/glrun.c),
  link line
  [`tools/glrun.sh`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/build-support/orbis/tools/glrun.sh)
- Caps probe:
  [`tools/glcaps.c`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/build-support/orbis/tools/glcaps.c)
- Chip identity:
  [`ac_gpu_info.c`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/ac_gpu_info.c#L787-L800),
  [`amd_family.c`](https://github.com/orbis-ports/mesa-ps4/blob/1a59cc147b54e3970814b37313e2f27357672e9d/src/amd/common/amd_family.c#L119-L121)
- Release bundle:
  [`orbis-mesa-1a59cc147b54`](https://github.com/orbis-ports/mesa-ps4/releases/tag/orbis-mesa-1a59cc147b54)

### 15.2 KodiPS4

- Stage D:
  [`app/src/stage_gnm.c`](https://github.com/donyila/KodiPS4/blob/freebuff/75ba26ef615539573c3c7a6d/app/src/stage_gnm.c)
  (label sentinel `#L405`; checkpoint 10 `#L412`; submission loop `#L467-L489`)
- Stage C:
  [`app/src/stage_gpu.c`](https://github.com/donyila/KodiPS4/blob/freebuff/75ba26ef615539573c3c7a6d/app/src/stage_gpu.c)
- VideoOut context:
  [`app/src/displayctx.c`](https://github.com/donyila/KodiPS4/blob/freebuff/75ba26ef615539573c3c7a6d/app/src/displayctx.c)
- Allocator:
  [`app/src/memalloc.c`](https://github.com/donyila/KodiPS4/blob/freebuff/75ba26ef615539573c3c7a6d/app/src/memalloc.c)

### 15.3 Upstream Kodi (pinned checkout in `env/xbmc`)

- `xbmc/windowing/X11/WinSystemX11GLESContext.cpp` lines 248-260: EGL config request.
- `xbmc/windowing/X11/GLContextEGL.cpp` lines 375-392: config validation.
- `system/shaders/GLES/2.0/`: runtime-compiled GUI shaders.

### 15.4 Third-party evidence

- Skate 3 on PS4: <https://github.com/OnlyMoisties/skate3-ps4>
- GTA IV on PS4: <https://github.com/plastikman/gta4-ps4>
- Eden/Switch on PS4: <https://github.com/alechurri/nx-on-orbis> (and its `docs/TECHNICAL.md`)
- Wine on PS4: <https://github.com/plastikman/orbis-win> (and its handoff notes)
- OrbisDesk hardware report (`AMD Liverpool (PS4) (RADV BONAIRE)`, 12.50):
  <https://github.com/jl-casella/OrbisDesk/blob/dev/docs/HARDWARE_G001.md>
- Project download site, "Tested on firmware 11.00": <https://prx0.com/>
- Maintainer research notes: <https://github.com/orbis-ports/ps4-mesa-docs>
