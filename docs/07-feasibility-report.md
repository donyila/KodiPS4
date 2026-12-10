# 7. Technical feasibility report

Date: December 2026. Console: PS4 Slim CUH-2116A, firmware 6.72, GoldHEN 2.4b16.5.
Toolchain: OpenOrbis.

## 7.1 Verdict

**Technically possible, high risk, long effort. Not a two-week project.**

A build of Kodi that runs, shows the Estuary UI, plays local files from USB with software
decoding and shows Persian subtitles is achievable. A build that matches desktop Kodi —
binary addons, Python addons, SMB with Kerberos, hardware decode of 1080p HEVC — is not
achievable with the current toolchain and is outside a realistic budget for one developer.

The decision point is graphics. If Kodi's shader needs can be met on GNM, the rest is
labour. If they cannot, the project stops at Phase 4.

## 7.2 What is proven to work on this console

Facts, not assumptions:

| Claim | Evidence |
|---|---|
| OpenOrbis builds and installs PKGs on 6.72 with GoldHEN | Used by every current homebrew release |
| SDL2 renders simple scenes | PS4-IPTV-Player, Stremio-PS4 |
| DualShock 4 input through `libScePad` | All listed projects |
| `libSceAudioOut` plays 48 kHz PCM | RetroArch audio driver in `libretro` |
| FFmpeg software-decodes H.264 at 1080p30/720p60 on the Jaguar CPU | OpenNOW-PS4, Stremio-PS4 |
| `libSceAvPlayer` plays MP4/H.264 and HLS | PS4-IPTV-Player, MediaPlayer4PS4 |
| `libSceVideodec2` decodes H.264 through GPU compute queues | Moonlight-PS4, OpenNOW-PS4, PS4GL_GNM |
| Piglet GLES runs only in `gde` and has no shader compiler on retail | flatz writeup, OpenOrbis issue #181, multiple ports |
| Sockets, threads, `mmap`, `stat` work | musl fork, all networking projects |
| `/data` is writable and persistent | All projects store settings there |

## 7.3 What is not proven and is a risk

| Risk | Likelihood | Effect | Mitigation |
|---|---|---|---|
| Kodi's runtime GLSL cannot be mapped to GNM | Medium-high (raised back) | Project stops at Phase 4 | **Front half tested:** 30 of 32 complete shader files convert from ES 1.00 to ES 3.10 and compile to SPIR-V with glslang 16.7.0, and 5 of 5 composed video variants pass. **Back half unproven:** `opengnm-psbc` does not build at commit `28697f0`, so no PS4 shader binary exists yet. See [10](10-shader-feasibility.md) §10.4 and §10.6 |
| `opengnm-psbc` stays unbuildable, or rejects OpenGL-flavour SPIR-V | Medium | No compiler for PS4 shader binaries | Fix the build or vendor Mesa NIR/ACO ourselves; test early, it is cheap on the host |
| The GL subset (buffers, FBOs, state, `glReadPixels`) is too large to emulate over GNM | Medium | Slipped schedule, not a stop | Measure in Phase 4 week 1 with a throw-away spike. Reuse the Kodi GUI draw pattern; keep the shim narrow |
| `opengnm-psbc` works on FW 9.00 but not on 6.72 | Medium | Shader path needs rework | Test one `psbc` shader in `t_gnm` in Phase 1, before any Kodi work |
| `opengnm` retail stubs (122 of 207 functions) hit a function Kodi needs | Medium | Missing capability | Check the function list against the renderer design in Phase 4; patch upstream if needed |
| Piglet is the only workable GL path, forcing `gde` and 768 MiB | Medium | Memory pressure on libraries with big textures | Measure Kodi's real RSS early. Reduce texture cache. Prefer own GNM |
| musl gaps (`iconv` tables, `getaddrinfo`, `mkstemp`, GNU extensions) | Medium | Many small build failures | Fix in patient rounds; keep a running `docs/port-notes.md` |
| Samba cannot be cross-compiled | High | No SMB | libsmb2 replacement, already designed in [05](05-component-matrix.md) |
| Python and binary addons impossible | High | Smaller ecosystem | Document as a limitation. Not a blocker for the core goal |
| 1080p software decode stutters | Medium | Poor playback on high-bitrate files | Cap to 720p guidance, use all 8 cores, tune `VideoPlayer` buffer; hardware decode in Phase 8 |
| Firmware symbols differ from the 6.72 dumps | Medium | Crashes | Verify every `libSce*` symbol against the 6.72 ps4libdoc dump before use |
| Thread stack of 64 KiB crashes Kodi | High if unhandled | Random crashes | Set stack size in our threads and in the `IAESink`/decoder worker creation |
| No debugger | Certain | Slow debugging | klog first, GoldHEN log viewer, aggressive logging behind a build flag |

## 7.4 Effort estimate

Based on comparable Kodi platform ports (Android took years of paid work; webOS and WASM
are still marked experimental) and on the scale of the platform layer:

| Work package | Realistic effort for one experienced developer |
|---|---|
| Toolchain bring-up, PKG install, first hardware tests | 2–4 weeks |
| Cross-compile all required libraries | 6–10 weeks |
| Kodi configures and boots to log with a stub window system | 4–6 weeks |
| Graphics (windowing + GL subset + GNM backend) | 2–4 months — the largest single block |
| Shader front end (transform + glslang) | started; 1–2 weeks to productise |
| Shader back end (psbc build, OpenGL SPIR-V, corpus) | 2–6 weeks, unknown until the tool builds |
| Shader cache and runtime fallback | 2–3 weeks after the back end works |
| Input, storage, VFS, settings | 3–4 weeks |
| Audio sink | 2–3 weeks |
| Video playback tuning | 4–8 weeks |
| Network (HTTP, NFS, SMB) | 3–5 weeks |
| Subtitles, fonts, Persian verification | 1–2 weeks |
| Polish, packaging, docs, release | 3–4 weeks |

Total to a usable 1.0: **roughly 10–18 months of focused work**, with a high chance of
partial failure in graphics. A demonstrable MVP (UI + local playback) is a realistic
6–9 month target.

## 7.5 Recommendation

Proceed, but staged, with a hard go/no-go after Phase 4 and a cheap early exit.

1. Do Phase 1 on the console first. It costs little and removes the largest unknowns about
   the environment.
2. Do not start the Kodi build until the toolchain, PKG install, USB access, audio and a
   GNM triangle are all demonstrated on this specific console.
3. Treat the graphics stack as the project's main engineering problem, and attack it with
   Kodi's real shader files and Kodi's real draw calls, not samples. The front end
   (GLSL → SPIR-V) is now measured; the back end (SPIR-V → PS4 binary) is blocked by a broken
   tool build. The GL subset is still the largest unknown.
4. Keep the integration surface small: new platform files, no edits to `guilib`,
   `VideoPlayer` or the library code except where the OS forces it. Every such edit goes in
   a patch file with a documented reason.

## 7.6 Feature verdict summary

| Requested feature | Verdict | Note |
|---|---|---|
| Kodi media library and interface | Feasible, after graphics | Depends on Phase 4 |
| DualShock 4 | Feasible | `libScePad` provider; touchpad and light bar can map to Kodi actions |
| Local USB storage | Feasible, needs test | `/mnt/usb0..7`; sandbox access must be verified on 6.72 |
| SMB | Feasible with libsmb2 | Not with Samba/libsmbclient |
| NFS | Feasible | libnfs, sockets only |
| HTTP/HTTPS | Feasible | libcurl + OpenSSL |
| Video playback | Feasible, software only at first | 720p reliable, 1080p uncertain |
| Audio playback | Feasible | 48 kHz PCM stereo/8ch |
| Persian subtitles | Feasible | Needs FriBidi, HarfBuzz, a Persian font and fontconfig config |
| Hardware video decode | Unlikely to be practical | `Videodec2` is H.264-only on the Slim in most reports; AvPlayer bypasses Kodi's player |
