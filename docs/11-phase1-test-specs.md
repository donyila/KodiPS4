# 11. Phase 1 test specifications

Five console tests and one host-only test. Each console test is a separate PKG with the same
skeleton, so a failure in one does not block the others. No Kodi code is involved.

| Test | Runs on | Status on 2026-12-10 |
|---|---|---|
| `t_pkg` | console | specified |
| `t_usb` | console | specified |
| `t_audio` | console | specified |
| `t_net` | console | specified |
| `t_shader_host` | **PC only** | partly executed: 30/32 shaders reach SPIR-V; psbc step blocked |
| `t_gnm` | console | specified |

**These are specifications, not results.** Nothing here has been built or run on a console.

## 11.0 Common design

### Layout

```
tests/
  common/
    log.h          # KLOG(level, fmt, ...) -> printf + sceKernelDebugOutText + file
    log.c
    result.h       # RESULT(name, ok) helper and the summary printer
    make.inc       # shared Makefile body, included by each test
  t_pkg/
  t_usb/
  t_audio/
  t_net/
  t_gnm/
```

### Common output rules

1. Every line starts with `[KODIPS4][<test>]`.
2. Every line goes to three places: `printf` (console), `sceKernelDebugOutText(0, …)` (klog),
   and `/data/kodips4/<test>.log` (read back over GoldHEN's FTP server). Three channels because
   Phase 0 lists "no debugger" as a risk and klog capture is question 14 in
   [09](09-open-questions.md).
3. Every test ends with a summary block:

```
[KODIPS4][t_usb] SUMMARY test=t_usb result=PASS checks=9 failed=0
[KODIPS4][t_usb] METRIC usb0_files=42 read_bytes=1048576 read_ms=3
```

4. Exit code 0 on pass, 1 on fail. The app does not call `exit()`; it logs the summary, shows
   the result on screen for 5 s, then returns from `main`.

### Common build and package flow

From the OpenOrbis `hello_world` sample, unchanged in shape **[verified in
`samples/hello_world/Makefile`]**:

```sh
export OO_PS4_TOOLCHAIN=/opt/OpenOrbis/PS4Toolchain    # release zip, exact version recorded
cd tests/t_usb
make                    # -> <CONTENT_ID>.pkg in the test directory
```

The Makefile does four things:

1. `clang --target=x86_64-pc-freebsd12-elf …` compiles the objects.
2. `ld.lld -m elf_x86_64 -pie --script $OO_PS4_TOOLCHAIN/link.x …` links the Orbis ELF.
3. `create-eboot` makes `eboot.bin`.
4. `PkgTool.Core sfo_new` + `sfo_setentry` writes `sce_sys/param.sfo`; `create-gp4` writes
   `pkg.gp4`; `PkgTool.Core pkg_build` writes the `.pkg`.

Package identity per test:

| Test | `TITLE_ID` | `CONTENT_ID` | `CATEGORY` |
|---|---|---|---|
| `t_pkg` (uses `hello_world`) | `BREW00083` | `IV0000-BREW00083_00-HELLOWORLD000000` | `gd` |
| `t_usb` | `KODIPS401` | `IV0000-KODIPS401_00-TESTUSB000000000` | `gd` |
| `t_audio` | `KODIPS402` | `IV0000-KODIPS402_00-TESTAUDIO0000000` | `gd` |
| `t_net` | `KODIPS403` | `IV0000-KODIPS403_00-TESTNET000000000` | `gd` |
| `t_gnm` | `KODIPS404` | `IV0000-KODIPS404_00-TESTGNM000000000` | `gd` |

`CATEGORY=gd` is what the sample sets and is what the port must use. A `gde` variant of
`t_pkg` measures the other memory category (see `t_pkg`, check 6).

### Common install and run procedure

1. Copy the `.pkg` to the root of a USB stick (FAT32 or exFAT).
2. Insert the stick, start GoldHEN 2.4b16.5.
3. Install through GoldHEN's package installer, or Debug Settings → Game → Package Installer.
   **[reported standard path; verify the menu names on 2.4b16.5]**
4. Start the app from the home screen.
5. Read the klog from GoldHEN's log viewer, or connect to GoldHEN's FTP server and download
   `/data/kodips4/<test>.log`.
6. Record the exact toolchain version, firmware, GoldHEN version and date with the result in
   `docs/port-notes.md`.

---

## 11.1 `t_pkg` — toolchain, PKG install, memory category

**Goal.** Prove the whole chain: install the toolchain, build, package, install on 6.72, run,
and read the memory situation. This is the cheapest test and it removes the largest number of
unknowns.

### Required APIs and libraries

| Item | Name |
|---|---|
| Link libraries | `-lc -lkernel -lc++` (as in the sample) |
| klog | `sceKernelDebugOutText(int32_t channel, const char*, ...)` **[verified in `orbis/libkernel.h`]** |
| Timing | `sceKernelGetProcessTime()` (µs) **[verified]** |
| Memory report | `sceKernelGetDirectMemorySize()`, `malloc` probing, `/proc` is **not** available |

### Source structure

```
t_pkg/
  Makefile          # copy of samples/hello_world/Makefile, TITLE_ID unchanged
  main.cpp
  sce_module/       # from the sample: libSceFios2.prx, libc.prx
  sce_sys/          # about/right.sprx, icon0.png, param.sfo (generated)
```

`main.cpp` does five things: print a banner, read the clock, allocate and touch memory in
16 MiB steps until `malloc` fails (recording the high-water mark), write the log file, print
the summary.

### Build commands

```sh
export OO_PS4_TOOLCHAIN=/opt/OpenOrbis/PS4Toolchain
cd tests/t_pkg
make
ls -l *.pkg eboot.bin
$OO_PS4_TOOLCHAIN/bin/linux/readoelf eboot.bin | head -40   # segment sizes, record them
```

### Expected output on the console

```
[KODIPS4][t_pkg] START build=phase1 toolchain=<version> date=<iso8601>
[KODIPS4][t_pkg] CHK 1 param_sfo_category=gd
[KODIPS4][t_pkg] CHK 2 app_started=1
[KODIPS4][t_pkg] CHK 3 klog_write=1
[KODIPS4][t_pkg] CHK 4 data_writable=1 file=/data/kodips4/t_pkg.log
[KODIPS4][t_pkg] METRIC malloc_high_water_mib=<n>
[KODIPS4][t_pkg] METRIC eboot_bytes=<n> seg0_bytes=<n>
[KODIPS4][t_pkg] SUMMARY test=t_pkg result=PASS checks=4 failed=0
```

### Console testing procedure

1. Install and start as in 11.0.
2. Confirm the app appears with the expected title and icon.
3. Read the log from `/data/kodips4/t_pkg.log`.
4. Repeat once with a `gde` copy of the package (`sfo_setentry … CATEGORY --value 'gde'`) and
   record the `malloc_high_water_mib` difference. Answer to question 2 in
   [09](09-open-questions.md).

### Klog diagnostics

| Symptom | Meaning | Next step |
|---|---|---|
| No `START` line | App did not start, or klog not captured | Check GoldHEN klog setting; check the app exits at once (resolution/init) |
| `CHK 4 data_writable=0 errno=…` | `/data` not writable under this jailbreak | Try `/temp0`; record; blocks settings persistence (Phase 5) |
| `malloc_high_water_mib` far below the expected category | Memory cap is lower than reported | Re-plan texture cache and video buffers |
| Install rejects the PKG | `param.sfo` or content id problem | Compare `sfo_dump` output with the working `hello_world` PKG |

### Pass / fail criteria

| # | Check | Pass |
|---|---|---|
| 1 | Toolchain builds the sample without edits | `make` returns 0 |
| 2 | PKG installs on 6.72 | App appears in the home screen |
| 3 | App runs and prints to klog | `START` line visible |
| 4 | `/data` is writable and persistent after a restart | Log file present after reboot |
| 5 | Memory numbers recorded | Both `gd` and `gde` values in `docs/port-notes.md` |

Time box: 1–2 days.

---

## 11.2 `t_usb` — USB filesystem access

**Goal.** Answer question 1 in [09](09-open-questions.md): can a homebrew app read
`/mnt/usb0…7` on 6.72 without extra permissions?

### Required APIs and libraries

| Item | Name |
|---|---|
| Libraries | `-lc -lkernel` (POSIX through the musl fork) |
| Directory listing | `opendir`, `readdir`, `closedir` |
| File read | `open`, `read`, `close`, `stat` |
| Space | `statfs` |
| Paths | `/mnt/usb0` … `/mnt/usb7`, `/app0`, `/data`, `/temp0` |

### Source structure

```
t_usb/
  Makefile
  main.cpp
```

`main.cpp`:

1. For `i` in 0…7: `stat("/mnt/usb<i>")`. Log `rc`, `errno`, `st_mode`.
2. For the first mount that exists: `opendir` + `readdir`, count entries, log the first 10 names.
3. `open("/mnt/usb<i>/ps4test.txt", O_RDONLY)`; read to EOF; log the byte count and the first
   64 bytes as hex.
4. `statfs` the mount; log block size, free blocks.
5. Repeat 3 on `/app0/assets/test.txt` (inside the package) and `/data/kodips4/t_usb_probe.txt`
   (write, then read back), as control cases.

The USB stick must contain `ps4test.txt` with at least 4096 bytes of known pattern, so a
correct read can be verified.

### Build commands

```sh
cd tests/t_usb && make
```

Copy the PKG and the test file to the same stick. Install from the stick.

### Expected output

```
[KODIPS4][t_usb] START
[KODIPS4][t_usb] CHK usb0_exists=1 errno=0 mode=0040755
[KODIPS4][t_usb] CHK usb1_exists=0 errno=2
[KODIPS4][t_usb] METRIC usb0_entries=7
[KODIPS4][t_usb] CHK usb0_file_open=1 bytes=4096 match=1
[KODIPS4][t_usb] CHK app0_control_open=1
[KODIPS4][t_usb] CHK data_write_read=1
[KODIPS4][t_usb] SUMMARY test=t_usb result=PASS checks=6 failed=0
```

### Console testing procedure

1. Stick inserted **before** the app starts. Record what happens when it is inserted after
   (there is no `inotify`; Kodi relies on rescan, not on events).
2. Run once with the stick on the front port and once on a rear port. Record the mount name.
3. Unplug during a read and record the `errno` (this is the error path Kodi must survive).

### Klog diagnostics

| Symptom | Meaning | Next step |
|---|---|---|
| All `/mnt/usb*` return `ENOENT` | Sandbox does not expose USB to this app type | Try the `gde` category; check GoldHEN mount settings; this is a project blocker for local playback |
| `usb0_exists=1` but `opendir` fails `EACCES` | Directory needs a permission the jailbreak does not grant | Record; ask on the OpenOrbis tracker |
| Read returns fewer bytes than `stat` says | Large-file or cache issue | Test with 1 MiB and 100 MiB files |
| `match=0` | Reading works but content is wrong | Check `O_DIRECT`/alignment assumptions |

### Pass / fail criteria

| # | Check | Pass |
|---|---|---|
| 1 | At least one `/mnt/usb*` mounts and lists | `usb0_entries > 0` |
| 2 | A 4 KiB file reads back identical | `match=1` |
| 3 | `/data` write+read works | `data_write_read=1` |
| 4 | Error path on removal does not crash | App logs the `errno` and continues |

Time box: 1 day.

---

## 11.3 `t_audio` — AudioOut 48 kHz PCM

**Goal.** Answer question 3: which grain sizes work without crackle, and what latency do they
give? Produce the numbers that `SinkAudioOut` will be designed around.

### Required APIs and libraries

| Item | Name |
|---|---|
| Libraries | `-lc -lkernel -lSceAudioOut -lSceUserService` |
| Init | `sceUserServiceInitialize(NULL)`, `sceAudioOutInit()` |
| Open | `sceAudioOutOpen(userId, ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0, grain, 48000, ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO)` |
| Output | `sceAudioOutOutput(handle, buf)`, and `sceAudioOutOutput(handle, NULL)` to block |
| Timing | `sceKernelGetProcessTime()` |

API forms **[verified in `samples/audio-wav/audio-wav/main.cpp`]**.

### Source structure

```
t_audio/
  Makefile
  main.cpp
```

`main.cpp`:

1. Generate a 440 Hz sine at 48 kHz, S16 stereo, 2 s, into one buffer. Apply a 10 ms fade in
   and out so a click is audible if the grain logic is wrong.
2. For each grain in {256, 512, 1024, 2048}: open, submit 2 s in grain-sized chunks, log the
   mean and worst submit time, close.
3. Play a 1 kHz tone for 10 s in a loop at grain 256 and count underruns (submit time greater
   than the grain duration).
4. Log the first and last buffer addresses passed, and the total frames submitted.

### Build commands

```sh
cd tests/t_audio && make
```

### Expected output

```
[KODIPS4][t_audio] START
[KODIPS4][t_audio] CHK open_grain256 handle=0x…
[KODIPS4][t_audio] METRIC grain=256 frames=96000 submit_mean_us=5300 submit_max_us=…
[KODIPS4][t_audio] METRIC grain=512 … (and 1024, 2048)
[KODIPS4][t_audio] METRIC underruns_10s=0
[KODIPS4][t_audio] SUMMARY test=t_audio result=PASS checks=5 failed=0
```

### Console testing procedure

1. Run with the TV at a fixed, low volume.
2. Listen for: a clean 440 Hz tone, no clicks at start/end, no crackle during the 10 s loop.
3. Record which grain sizes play and which fail to open (`sceAudioOutOpen` return value).
4. Repeat after switching the audio output in the PS4 settings (TV vs optical vs headset), and
   record whether the handle must be reopened.

### Klog diagnostics

| Symptom | Meaning | Next step |
|---|---|---|
| `open` returns negative | Port/format/rate rejected | Log the exact return code; try 8-channel format |
| Tone but clicks | Grain boundaries misaligned | Submit whole grains of `grain` frames, never partial |
| Crackle only at 2048 | Grain too large for the buffer | Use 256 or 512 in the sink |
| Underruns in the 10 s loop | Blocking model misunderstood | Always call `sceAudioOutOutput(h, NULL)` before the data call, as the sample does |

### Pass / fail criteria

| # | Check | Pass |
|---|---|---|
| 1 | At least grain 256 opens at 48 kHz S16 stereo | Handle ≥ 0 |
| 2 | 2 s tone is audible and clean at 256 | Audible, no click |
| 3 | 10 s loop has no underrun | `underruns_10s=0` |
| 4 | Submit timing recorded per grain | Numbers in `docs/port-notes.md` |
| 5 | Other grain sizes classified | Table of open/fail per size |

Time box: 1 day.

---

## 11.4 `t_net` — HTTP throughput and DNS

**Goal.** Measure real TCP throughput and prove name resolution, for the HTTP, NFS and SMB
paths in Phases 6–7.

### Required APIs and libraries

| Item | Name |
|---|---|
| Libraries | `-lc -lkernel -lSceNet` (musl sockets resolve to the system network stack) |
| Name resolution | `getaddrinfo`, `freeaddrinfo` |
| Sockets | `socket`, `connect`, `send`, `recv`, `close` |
| Timing | `sceKernelGetProcessTime()` |
| Module load (if needed) | `sceSysmoduleLoadModule(ORBIS_SYSMODULE_NET)` |

### Source structure

```
t_net/
  Makefile
  main.cpp
```

`main.cpp`:

1. `getaddrinfo("<host>", "80")` for a DNS name and for a raw IPv4 literal. Log the resolved
   addresses, IPv4 and IPv6.
2. Open a socket, connect with a 5 s timeout (`select` for writability).
3. Send `GET /<file> HTTP/1.1` with `Host:` and `Connection: close`.
4. `recv` in 64 KiB chunks until EOF or 16 MiB. Sum the bytes and the wall time.
5. Print throughput in MiB/s and the first 64 bytes of the response (status line).
6. Repeat three times and report the median.

The server is either the host PC on the same LAN (`python3 -m http.server 8000` with a 64 MiB
file) or a public mirror. Use the LAN server for the throughput number; the internet only proves
that TLS-less HTTP and DNS work.

### Build commands

```sh
cd tests/t_net && make
```

### Expected output

```
[KODIPS4][t_net] START
[KODIPS4][t_net] CHK dns_name=1 addr=192.168.1.10 family=AF_INET
[KODIPS4][t_net] CHK dns_ipv6=<0|1>
[KODIPS4][t_net] CHK connect_ms=3
[KODIPS4][t_net] METRIC bytes=67108864 elapsed_ms=… mib_per_s=…
[KODIPS4][t_net] METRIC median_mib_per_s=… (3 runs)
[KODIPS4][t_net] SUMMARY test=t_net result=PASS checks=4 failed=0
```

### Console testing procedure

1. Wired connection preferred; repeat on Wi-Fi and record both.
2. Run against the LAN server, then against a 1 MiB file on the internet.
3. Record whether `getaddrinfo` resolves the LAN hostname (`.local` names need mDNS, which is
   not present) and whether IPv6 is returned.

### Klog diagnostics

| Symptom | Meaning | Next step |
|---|---|---|
| `EAI_AGAIN` for a name | DNS not configured for this process | Check console network settings; try the literal IP |
| Connect times out | Firewall or wrong subnet | Ping from the PC; check the PS4 IP |
| Throughput under 10 MiB/s | Window size or buffer size too small | Raise socket buffers; measure again |
| Truncated body | `Connection: close` handling | Read until EOF, not until `Content-Length` alone |

### Pass / fail criteria

| # | Check | Pass |
|---|---|---|
| 1 | Name resolves to an address | `dns_name=1` |
| 2 | TCP connect succeeds | `connect_ms` recorded |
| 3 | 64 MiB transfers completely | `bytes=67108864` |
| 4 | Throughput number recorded | Median in `docs/port-notes.md` |

Time box: 1 day.

---

## 11.5 `t_shader_host` — host-only shader conversion (no console)

**Goal.** Turn real Kodi GLSL ES 1.00 shaders into SPIR-V and then into PS4 shader binaries,
with recorded tool versions, before any console graphics work. This test runs on the PC and
needs no PS4.

**Why it exists.** The first version of this plan assumed one command was enough. It is not:
glslang rejects `#version 100` for SPIR-V, and `opengnm-psbc` did not build at its current
commit. Both facts were found by this test and are recorded in
[10](10-shader-feasibility.md).

It does **not** block `t_usb`, `t_audio` or `t_net`. Those need no shader work, and this test
must not delay them.

### Required tools and APIs

| Item | Exact version used on 2026-12-10 |
|---|---|
| Kodi shader source | `xbmc/xbmc`, `system/shaders/GLES/2.0/` (37 files), pinned to commit `9c3d30538c7d4585b8431cad0df0fac1f457a17a` |
| glslang | official release 16.7.0, `glslangValidator` 11:16.7.0 |
| `opengnm-psbc` | commit `28697f0` |
| Python | 3.x for the transform and the composition script |
| No console, no OpenOrbis toolchain | — |

### Source structure

```
tests/shader-host/
  transform.py      # ES 1.00 -> ES 3.10, per stage; comments and directives untouched
  test_transform.py # 13 unit tests for the transform (no network, no console)
  compose.py        # reproduces Kodi's InsertSource order for the video shader
  spirv-flavour/    # 5 small shaders used only to compare -V and -G
  runner.py         # the test itself: download, transform, compile, optional back end
  run.sh            # wrapper; exit codes below
  results.txt       # the record of the last run, including the Kodi commit
  README.md         # how to run it and what each result means
```

No Kodi shader file is copied into this repository. `run.sh` downloads them.

### Build and test commands

```sh
cd tests/shader-host
./run.sh                 # transform tests, then the corpus; writes results.txt

# single file, for debugging
python3 transform.py in.vert vert > out.vert
 glslangValidator -G -S vert --auto-map-locations out.vert -o out.vert.spv
```

The full matrix also composes the video shader and repeats it with the Kodi define prefixes
(`XBMC_YV12`, `XBMC_NV12`, `KODI_LIMITED_RANGE`, `XBMC_DITHER`, `KODI_TONE_MAPPING_HABLE`,
`KODI_TRANSFER_PQ`), and compiles the `spirv-flavour/` probes with both `-V` and `-G`.

### Pinned source

`KODI_REF` may be a branch, a tag or a SHA. The runner resolves it to a full commit SHA with
the GitHub API, writes the SHA and its date into `results.txt`, and downloads every file from
that SHA. To repeat an old run: `KODI_REF=<sha from results.txt> ./run.sh`.

### Exit status

| Code | Meaning |
|---|---|
| 0 | PASS — front end, composed shader, flavour probes and back end all ran and passed |
| 1 | FAIL — an unexpected compile failure, a missing or failing `PSBC`, or a wrong flavour result |
| 2 | `glslangValidator` not found |
| 3 | BLOCKED — everything ran except the PSBC back end, which was skipped or absent |

A run with no `PSBC` can never return 0: the complete pipeline is not proven, so it returns 3.
When `PSBC` is set, every module it rejects makes the run FAIL (code 1), and the summary prints
a per-flavour count, for example `psbc flavour -G ok=0 fail=35`, so a flavour that the back end
does not accept is visible.

### Expected output

```
kodi commit: 9c3d30538c7d4585b8431cad0df0fac1f457a17a
A. OpenGL-flavour SPIR-V (-G) on the Kodi corpus
vert     gles_shader.vert                         SPV_OK    6328 B
frag     gles_shader_default.frag                 SPV_OK     620 B
-        gles_tonemap.frag                        INCLUDE (spliced into another shader)
frag     gles_shader_rgba_oes.frag                SPV_KNOWN_FAIL samplerExternalOES (Android external texture)

C. SPIR-V flavour probes
quad.vert      vert   -V   SPV_OK    820 B
uniform.vert   vert   -V   SPV_REJECTED as expected
uniform.vert   vert   -G   SPV_OK   1204 B
...
summary: files=37 convert_ok=32 convert_fail=0 spv_ok=30 spv_fail=0 known_fail=2 include_only=5
summary: composed_ok=5 composed_fail=0 (of 5 define sets)
summary: flavour_ok=10 flavour_fail=0
summary: psbc_ok=0 psbc_fail=0 psbc_skipped=38
RESULT: BLOCKED (exit 3)
```

### Test procedure

1. Run `test_transform.py`; stop if it fails.
2. Resolve `KODI_REF` to a commit SHA and download the 37 files from that SHA.
3. For each file: transform, compile with `-G`, record exit code, SPIR-V size and any error.
4. Compose `gles_yuv2rgb_basic.frag` + tonemap + dither uniforms + dither body, then compile
   with each define set. Any failure here is a test failure.
5. Compile the `spirv-flavour/` probes with `-V` and with `-G` and compare each result with
   the expected one.
6. If `PSBC` is set, run every `.spv` through it with `-4` and count the results per flavour.
7. Write `results.txt` with the commit SHA, versions, commands and output, then exit with the
   code from the table above.

### Diagnostics and what each failure means

| Output | Meaning | Action |
|---|---|---|
| `ES shaders for SPIR-V require version 310 or higher` | The transform did not run | Check `transform.py` |
| `statement must appear first in es-profile shader` | `#version` is not line 1 | The transform must move it above the legal comment |
| `non-opaque uniforms outside a block` | `-V` was used instead of `-G` | Use `-G` |
| `samplerExternalOES` | Android external texture | Skip: not applicable to PS4 |
| `config.mak: No such file` | psbc build is not complete at this commit | Record as blocked; do not patch silently |
| psbc rejects OpenGL-flavour SPIR-V | Back end expects Vulkan-flavour | Record; the shader path stays unproven |

### Pass / fail criteria

| # | Check | Pass |
|---|---|---|
| 1 | Transform unit tests | 13/13 |
| 2 | Transform runs on all 37 files | 37/37 processed, 0 convert failures |
| 3 | SPIR-V for every complete shader except the 2 Android-only ones | 30/30 |
| 4 | Composed video shader with 5 define sets | 5/5 |
| 5 | Flavour probes match the expected result | 10/10 |
| 6 | `psbc` builds | `libpsbc.a` and the CLI exist |
| 7 | `psbc -4` accepts the corpus | 30/30, or a written reason per file |
| 8 | `psbc` accepts the **OpenGL** flavour | at least the `-G` modules, counted per flavour |

Checks 1–5 pass today. Checks 6–8 fail today, and that is the recorded state: the run ends
`RESULT: BLOCKED (exit 3)`.

### Time box

1 day for checks 1–4 (done). Unknown for 5–6 until the tool builds.

---

## 11.6 `t_gnm` — native GNM graphics

**Goal.** Prove that the GPU can be driven from a `gd` app on 6.72, and that a shader compiled
by `opengnm-psbc -4` loads and draws. This is the smallest possible version of the Phase 4
question (question 15 in [09](09-open-questions.md)).

The test has two stages, deliberately separate:

- **5a — VideoOut only.** Clear the framebuffer on the CPU, submit a flip, wait for the flip
  event. If this fails, nothing else can work, and the failure is in `libSceVideoOut`, not GNM.
- **5b — GNM draw.** Draw one full-screen triangle with a `psbc` VS+PS pair that outputs a
  fixed colour. If 5a passes and 5b fails, the failure is in GNM/PM4 or in the shader binary.

### Required APIs and libraries

| Item | Name | Source |
|---|---|---|
| VideoOut | `sceVideoOutOpen`, `sceVideoOutSetBufferAttribute`, `sceVideoOutRegisterBuffers`, `sceVideoOutSubmitFlip`, equeue wait | `samples/_common/graphics.h` (Scene2D) **[verified]** |
| Direct memory | `sceKernelAllocateDirectMemory`, `sceKernelMapDirectMemory` | `orbis/libkernel.h` **[verified]** |
| GNM | `sceGnmSetVsShader`, `sceGnmSetPsShader`, `sceGnmDrawIndexAuto`, `sceGnmSubmitCommandBuffers`, `sceGnmSubmitDone` | opengnm headers; confirm each against the 6.72 `ps4libdoc` dump |
| Shader compiler | `opengnm-psbc -4` (host, at build time) | opengnm-psbc |
| Link | `-lc -lkernel -lSceVideoOut -lSceGnmDriver` + `libopengnm.a` (orbis backend) | opengnm `config.orbis.mak` |

### Source structure

```
t_gnm/
  Makefile
  main.cpp
  shaders/tri.vert            # #version 450, attribute triangle (valid in both flavours)
  shaders/tri.frag            # fixed colour
  shaders/tri.vert.vk.spv     # generated by glslangValidator -V
  shaders/tri.vert.gl.spv     # generated by glslangValidator -G
  shaders/tri.vert.vk.sb      # generated by opengnm-psbc -4
  shaders/tri.frag.vk.sb
  shaders/sb2c.py             # turns .sb into a C array so eboot.bin is self-contained
  gen/shaders.h               # generated
```

The shaders are written for this test, not taken from Kodi. They are 20 lines each. The point
is to prove the toolchain and the driver, not to prove Kodi's shaders (that is Phase 4).

**Both SPIR-V flavours must be tried.** `-V` (Vulkan) accepts this triangle because it has no
plain uniforms. Kodi's shaders do have plain uniforms, and only `-G` (OpenGL) accepts those, so
the triangle is built twice:

```sh
glslangValidator -V -S vert shaders/tri.vert -o shaders/tri.vert.vk.spv   # smallest input
opengnm-psbc -s vertex -f shaders/tri.vert.vk.spv -o shaders/tri.vert.vk.sb -4

glslangValidator -G -S vert shaders/tri.vert -o shaders/tri.vert.gl.spv   # Kodi-like flavour
opengnm-psbc -s vertex -f shaders/tri.vert.gl.spv -o shaders/tri.vert.gl.sb -4
```

Record which of the two `psbc` accepts. A successful `-V` triangle is **not** evidence that
Kodi's shaders will compile: the host test in `11.5` shows `-V` rejects a plain uniform with
`non-opaque uniforms outside a block` while `-G` accepts it.

### Build commands

```sh
export OO_PS4_TOOLCHAIN=/opt/OpenOrbis/PS4Toolchain

# 1. shaders (host), both flavours
glslangValidator -V -S vert shaders/tri.vert -o shaders/tri.vert.vk.spv
glslangValidator -V -S frag shaders/tri.frag -o shaders/tri.frag.vk.spv
glslangValidator -G -S vert shaders/tri.vert -o shaders/tri.vert.gl.spv
glslangValidator -G -S frag shaders/tri.frag -o shaders/tri.frag.gl.spv
opengnm-psbc -s vertex   -f shaders/tri.vert.vk.spv -o shaders/tri.vert.vk.sb -4
opengnm-psbc -s fragment -f shaders/tri.frag.vk.spv -o shaders/tri.frag.vk.sb -4
opengnm-psbc -s vertex   -f shaders/tri.vert.gl.spv -o shaders/tri.vert.gl.sb -4
opengnm-psbc -s fragment -f shaders/tri.frag.gl.spv -o shaders/tri.frag.gl.sb -4
python3 shaders/sb2c.py shaders/tri.vert.vk.sb shaders/tri.frag.vk.sb > gen/shaders.h

# 2. app
cd tests/t_gnm && make
```

The `psbc` host build needs a C11 and C++17 compiler, GNU Make, Python 3 with `mako`, and the
opengnm headers **[verified in the psbc README]**. All of this is host-only; nothing is
installed on the console.

### Expected output

```
[KODIPS4][t_gnm] START
[KODIPS4][t_gnm] CHK 5a videoout_open=1 handle=0x…
[KODIPS4][t_gnm] CHK 5a buffers_registered=2
[KODIPS4][t_gnm] CHK 5a flip_ok=1 flip_ms=…
[KODIPS4][t_gnm] CHK 5b gnm_init=1
[KODIPS4][t_gnm] CHK 5b shader_vs_bytes=<n> shader_ps_bytes=<n> crc_ok=1
[KODIPS4][t_gnm] CHK 5b submit_ok=1 frames=600
[KODIPS4][t_gnm] METRIC frames_per_s=… gpu_hang=0
[KODIPS4][t_gnm] SUMMARY test=t_gnm result=PASS checks=6 failed=0
```

On screen: 5 s of solid colour, then 10 s of the triangle, then the app exits.

### Console testing procedure

1. Run 5a alone first (`--stage=5a` argument). Confirm the screen changes colour and returns.
2. Run 5b. Confirm a triangle appears and stays smooth for 600 frames.
3. Leave it running for 5 minutes to check for a thermal or memory failure.
4. If 5b hangs the console, power-cycle and re-run with `--frames=1`.
5. Record: firmware 6.72, GoldHEN version, `psbc` commit, opengnm commit, `eboot.bin` size.

### Klog diagnostics

| Symptom | Meaning | Next step |
|---|---|---|
| 5a fails at `sceVideoOutOpen` | VideoOut refused for this app category | Try `gde`; check resolution attribute |
| 5a passes, 5b `gnm_init` fails | opengnm's init sequence does not match 6.72 | Report to opengnm; try the freegnm init path |
| 5b `crc_ok=0` | Shader container mismatch | Check `psbc -4`; run `verify_sb.py` on the host |
| Black screen, no hang | Draw submitted but nothing rasterised | Check render target, viewport and fetch shader |
| Hard hang / GPU timeout | PM4 stream invalid | Reduce to 1 frame; disable the draw; bisect packets |

### Pass / fail criteria

| # | Check | Pass |
|---|---|---|
| 5a.1 | VideoOut opens and flips | Screen colour changes, `flip_ok=1` |
| 5a.2 | Flip event wait works | No busy loop, `flip_ms` plausible (~16 ms at 60 Hz) |
| 5b.1 | `psbc` shader binary loads | No firmware error, `crc_ok=1` |
| 5b.2 | Triangle renders | Visible on screen, correct colour |
| 5b.3 | 600 frames without a hang | `gpu_hang=0` |
| 5b.4 | 5 minutes stable | No crash, no thermal shutdown |

Time box: 3–5 days, including toolchain fights.

---

## 11.6 Execution order and dependencies

| Order | Test | Depends on | Why this position |
|---|---|---|---|
| 1 | `t_pkg` | — | Cheapest; unlocks install/run/log for everything else |
| 2 | `t_usb` | `t_pkg` | Local playback is a core requirement; one day |
| 3 | `t_audio` | `t_pkg` | Independent of graphics; gives design numbers early |
| 4 | `t_net` | `t_pkg` | Independent; can run while `t_gnm` is being debugged |
| 5 | `t_shader_host` | host only | No console and no dependency on 1–4. Run it in parallel at any time; it must not delay them |
| 6 | `t_gnm` | `t_pkg`, and `t_shader_host` check 5 | Highest risk, needs the most time; do it last so a hang does not block the others |

`t_usb`, `t_audio` and `t_net` can run in any order after `t_pkg`. `t_shader_host` is
independent of all of them. `t_gnm` must not start before the toolchain version is fixed,
because its result is only meaningful with a recorded toolchain, opengnm and psbc commit.

If `t_shader_host` check 5 still fails when the others are finished, `t_gnm` still runs: it
tests VideoOut and GNM with its own hand-written shader, and that result is useful on its own.

## 11.7 What Phase 1 does not test

- Piglet, in any form (Phase 4 backup path).
- Kodi's own shaders (Phase 4).
- Hardware video decode (Phase 8).
- SMB, NFS (Phase 7).
- Anything with a UI (Phase 4/5).

## Sources

- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/blob/master/samples/hello_world/Makefile>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/blob/master/samples/_common/graphics.h>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/blob/master/samples/audio-wav/audio-wav/main.cpp>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/blob/master/include/orbis/libkernel.h>
- <https://github.com/PS4-OpenGNM/opengnm-psbc>
- <https://github.com/PS4-OpenGNM/opengnm>
- <https://github.com/idc/ps4libdoc>
