# 9. Open questions

Facts that only testing on the target console can settle. Each one has an owner phase.

| # | Question | Phase | Why it matters |
|---|---|---|---|
| 1 | Does a homebrew app on 6.72 read `/mnt/usb0` without extra permissions? | 1 | Local storage is a core requirement |
| 2 | How much memory does a `gd` app get on the Slim, and how much in `gde`? | 1 | Decides whether Piglet is even an option |
| 3 | Does `libSceAudioOut` accept grains other than the default sizes without crackle? | 1 | Audio latency design |
| 4 | Can a Kodi-sized binary (tens of MB of code) be linked and loaded? | 3 | Orbis has a size limit per segment; the limit is not documented publicly |
| 5 | Do all 37 files in `system/shaders/GLES/2.0/` compile through `glslang` + `opengnm-psbc -4` with the define prefixes Kodi uses, and do the binaries render correctly? **Partly answered:** 30/32 reach SPIR-V and 5/5 composed variants pass; psbc is blocked by a broken host build | 1, then 4 | The central risk |
| 6 | Does Piglet accept Kodi's framebuffer-object usage if we went that route? | 4 | Backup path, still untested |
| 15 | Does a `psbc` shader binary from FW 9.00 validation also load on 6.72? | 1 (`t_gnm`) | Decides whether the shader path is available at all |
| 16 | Which GL calls does Kodi's GUI really make per frame, and in what order? | 4 | Sizes the GL subset shim |
| 17 | How large is `eboot.bin` with `glslang` + `libpsbc` linked in, and does the loader accept it? | 4 | Decides runtime compile (B) vs build-time cache (A) |
| 18 | Does the firmware reject shader binaries whose resource table layout differs from Kodi's uniform set? | 4 | Resource binding design |
| 19 | Does `opengnm-psbc` accept **OpenGL-flavour** SPIR-V (`glslang -G`)? Its tests use Vulkan-flavour (`-V`), which Kodi's plain uniforms cannot produce | 1 (`t_shader_host`) | Without this, every Kodi shader needs a uniform-block rewrite |
| 20 | Can the vendored Mesa tree in `opengnm-psbc` be built at all, or must we build NIR/ACO ourselves? | 1 (`t_shader_host`) | Decides whether the back end exists |
| 7 | Does `libSceVideodec2` on 6.72 / Slim accept HEVC at all? | 8 | Hardware decode value |
| 8 | What is the real throughput of software decode on this Slim for 1080p H.264? | 6 | Feature promise |
| 9 | Does the system resolver resolve local hostnames and IPv6? | 7 | SMB/NFS discovery |
| 10 | Does musl's iconv handle Windows-1256 (Persian legacy encoding)? | 2 | Subtitle coverage |
| 11 | What is the maximum executable size the package loader accepts? | 3 | If it is small, the app needs a PRX split |
| 12 | Does the thread stack default (64 KiB) break Kodi's worker threads? | 3 | Stability |
| 13 | Does SQLite WAL mode work on the `/data` filesystem? | 5 | Library database integrity |
| 14 | Does GoldHEN on 6.72 keep klog readable after a crash? | 1 | The only debugging channel |

## How to close a question

1. Write the test as a small program or a log line, run it on the console.
2. Record the exact result, with the console, firmware, toolchain version and date.
3. Move the answer into the relevant document and remove the row here.

Results go in `docs/port-notes.md`, which is created in Phase 1.
