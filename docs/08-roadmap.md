# 8. Roadmap

Each phase has an exit criterion. The next phase does not start until the current phase
result is written here and committed. One commit per completed milestone.

## Phase 0 — Research and planning (complete)

Deliverables: this documentation set.

Exit criterion: feasibility report and roadmap reviewed. **Met.**

## Phase 1 — Environment proof (2–4 weeks)

Goal: prove the toolchain and the console do what we need, with no Kodi code.

Work:

1. Install the OpenOrbis release toolchain on Debian 13.8 under WSL2. Record the exact
   version.
2. Build the `hello_world` sample, wrap it in a PKG, install it on the 6.72 console, run
   it.
3. Write four small test programs and run each on the console:
   - `t_usb`: list `/mnt/usb0`, read a file, report `errno`
   - `t_audio`: open `libSceAudioOut` at 48 kHz and play 2 s of a sine
   - `t_net`: connect to an HTTP server, fetch 1 MB, report throughput
   - `t_gnm`: clear the screen to a colour through GNM and flip at 60 Hz
4. Record memory available in `gd` and `gde` as measured on this console.

Exit criterion: all four tests log a pass on klog, and the numbers are written into
`docs/port-notes.md`.

## Phase 2 — Dependency cross-compilation (6–10 weeks)

Goal: a sysroot with every required library, plus one test program that links and runs.

Order (each one builds before the next starts):

```
zlib -> sqlite3 -> openssl -> curl -> freetype -> fribidi -> harfbuzz -> libass
     -> ffmpeg (software only) -> taglib -> lzo2 -> pcre2 -> tinyxml2 -> exiv2
```

Exit criterion: a test binary that opens an SRT file with libass, decodes one H.264 frame
with FFmpeg, converts UTF-8 with iconv and writes a PNG, runs on the console.

Decision to record: `tools/depends` target versus standalone sysroot ([03](03-dependencies.md), 3.4).

## Phase 3 — Kodi configures and boots (4–6 weeks)

Goal: Kodi starts on the console and reaches its shutdown path, with a stub window system.

Work:

1. Add `CORE_SYSTEM_NAME=ps4`: `cmake/scripts/ps4/`, `cmake/treedata/ps4/`,
   `cmake/installdata/ps4/`.
2. `xbmc/platform/ps4/`: `CPlatformOrbis`, paths (`/data/kodi`, `/app0`), temp dir, locale
   workaround, no-op power management.
3. `xbmc/windowing/ps4/WinSystemPS4` with a stub renderer that discards draw calls.
4. Disable: Python, binary addons, CEC, Blu-ray, UPower, DBus, Avahi, optical.
5. Fix compile errors library by library and keep a list in `docs/port-notes.md`.

Exit criterion: the app reaches the splash screen, loads settings, writes
`/data/kodi/temp/kodi.log`, and exits cleanly on a controller button press.

## Phase 4 — Graphics (3–6 months, GO/NO-GO)

Goal: Kodi's GUI at 1920x1080 at a stable frame rate.

Work:

1. `CRenderSystemGNM` against `libSceVideoOut` + GNM: texture upload, draw, present, clip,
   screenshots.
2. The shader path. Two candidates, decided by a one-week spike on Kodi's real shaders:
   - **A:** offline GLSL→GCN compile, shader binaries packed into the app, `CShader`
     patched to load them by hash.
   - **B:** a hand-written fixed shader set covering the GUI and video renderer cases, with
     `CShader` replaced for `TARGET_PS4`.
3. `CRendererGNM` for video: NV12/I420 → RGB with SSE2, drawn as a textured quad.

Exit criterion: the Estuary home screen renders correctly, fonts and images are correct,
and the frame rate holds 60 fps on static screens. **If this fails, the project stops and
the reason is documented.**

## Phase 5 — Input, storage, settings (3–4 weeks)

1. `CPeripheralProviderPS4`: buttons, sticks, touchpad, Options/Share mapping, hotkeys for
   stop/OSD.
2. Filesystem: `/mnt/usb0..7` and `/data` sources in the file browser.
3. Settings persistence under `/data/kodi`.
4. Library scan of a USB folder: movie NFO, posters, playback from the list.

Exit criterion: browse a USB folder in the UI, scrape nothing, set a poster manually, start
a playback and stop it, with settings surviving a restart.

## Phase 6 — Audio and video playback (6–11 weeks)

1. `SinkAudioOut` at 48 kHz, resampling, latency reporting, no passthrough.
2. Software video decode tuning: thread count, buffer sizes, `CProcessInfoPS4`.
3. A/V sync check with a test file that has a clap and a tone.

Exit criterion: a 720p H.264 MKV from USB plays with sound in sync for 30 minutes, and a
1080p file plays with a documented frame-drop rate. Numbers go in `docs/port-notes.md`.

## Phase 7 — Network (3–5 weeks)

1. HTTP/HTTPS through libcurl + OpenSSL; certificate bundle in the package.
2. NFS through libnfs.
3. SMB: build libsmb2, add `CSMB2File`, evaluate once more whether libsmbclient is
   feasible. Record the decision.
4. Persian subtitle verification: SRT and ASS with RTL shaping, bundled font, legacy
   encoding file.

Exit criterion: play one file over each of SMB, NFS and HTTP, with Persian subtitles
correct on screen.

## Phase 8 — Optional decode and addons (open-ended)

1. `CDVDVideoCodecPS4` over `libSceVideodec2` with automatic FFmpeg fallback.
2. Re-evaluate Python and binary addons if a static linking path exists.

Exit criterion: hardware decode plays 1080p H.264 on the Slim, or the attempt is closed
with a written result.

## Phase 9 — Release (3–4 weeks)

1. PKG packaging in a reproducible script; `param.sfo`, icon, version.
2. `NOTICE`, `LICENSE`, source tag for the release.
3. User documentation: install, controller map, supported formats, known limits.
4. First tagged release, published with the source.

## Milestone table

| Phase | Result | Gate |
|---|---|---|
| 0 | Docs | none |
| 1 | Toolchain and hardware proven | must pass |
| 2 | Sysroot complete | must pass |
| 3 | Kodi boots to log | must pass |
| 4 | GUI at 1080p | **go/no-go** |
| 5 | Input, storage, library | must pass |
| 6 | Playback with audio | must pass |
| 7 | Network and subtitles | must pass |
| 8 | Hardware decode | optional |
| 9 | Release | final |
