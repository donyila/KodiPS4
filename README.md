# KodiPS4

Native port of Kodi Media Center to Sony PlayStation 4 (Orbis OS), packaged as an installable PKG.

**Status: Phase 0 (research and planning) is complete and was reviewed. Phase 1 has started: a native PS4 test application and an installable PKG exist in [app/](app/README.md). No Kodi code has been modified.**

Licensed under GPL-2.0-or-later. See [LICENSE.md](LICENSE.md) and [LICENSE](LICENSE).

## Target environment

| Item | Value |
|---|---|
| Console | PS4 Slim CUH-2116A |
| Firmware | 6.72 |
| Jailbreak | GoldHEN 2.4b16.5 |
| Development OS | Debian 13.8 on WSL2 (Windows 11 Enterprise) |
| Architecture | x86_64, Orbis OS (FreeBSD 9 derived) |
| Toolchain | OpenOrbis PS4 Toolchain (Clang + lld, musl libc fork) |

## Goal

A standalone native Kodi application, installed from a PKG, that supports:

- Kodi media library and interface
- DualShock 4 controller
- Local USB storage
- Network sources: SMB, NFS, HTTP
- Video and audio playback
- Persian subtitles
- Hardware-accelerated video decode where technically possible

## Documentation

| Document | Content |
|---|---|
| [docs/01-kodi-architecture.md](docs/01-kodi-architecture.md) | How Kodi is built and how its platform layer works |
| [docs/02-orbis-platform.md](docs/02-orbis-platform.md) | OpenOrbis and Orbis OS: what is available, what is not |
| [docs/03-dependencies.md](docs/03-dependencies.md) | Every Kodi dependency and its PS4 status |
| [docs/04-graphics-audio-video.md](docs/04-graphics-audio-video.md) | SDL, graphics, audio and decode on PS4 |
| [docs/05-component-matrix.md](docs/05-component-matrix.md) | Reuse, port or replace, with justification |
| [docs/06-licensing.md](docs/06-licensing.md) | License obligations for Kodi and each dependency |
| [docs/07-feasibility-report.md](docs/07-feasibility-report.md) | Technical feasibility verdict, risks, effort |
| [docs/08-roadmap.md](docs/08-roadmap.md) | Phased plan with exit criteria |
| [docs/09-open-questions.md](docs/09-open-questions.md) | Facts that only hardware testing can settle |
| [docs/10-shader-feasibility.md](docs/10-shader-feasibility.md) | GLSL to PS4 shader binaries: what can be reused, the exact path, what is unproven |
| [docs/11-phase1-test-specs.md](docs/11-phase1-test-specs.md) | Specifications for the five Phase 1 console tests and one host shader test |
| [docs/12-phase0-review.md](docs/12-phase0-review.md) | Review of Phase 0: corrections, downgraded claims, open items |
| [app/README.md](app/README.md) | Native PS4 test application: source, build, PKG, install steps |

## Project rules

1. Do not assume that Linux APIs exist on Orbis OS. Check each one.
2. Do not assume that a PS4 library works. Test it on the console first.
3. Do not replace a Kodi component without a written technical reason.
4. Do not commit binaries, PKG files or build directories.
5. Keep each change small, documented and testable.
6. Make one Git commit per completed milestone.
7. Do not start the next phase before the current phase result is reported.

## Current phase result

Phase 0 is complete and reviewed. The result is the feasibility report in
[docs/07-feasibility-report.md](docs/07-feasibility-report.md), the roadmap in
[docs/08-roadmap.md](docs/08-roadmap.md), and the review in
[docs/12-phase0-review.md](docs/12-phase0-review.md).

**Short verdict:** the port is technically possible, but high risk. Phase 4 (graphics) is the
go/no-go gate.

What the review changed:

- Kodi's shaders are 37 GLSL ES 1.00 **files** with a `#define` prefix. A host test converted
  30 of the 32 complete files to GLSL ES 3.10 and compiled them to SPIR-V, plus 5 of 5 composed
  video variants. glslang rejects `#version 100`, so a transform is required. See
  [docs/10](docs/10-shader-feasibility.md) and `tests/shader-host/`.
- The **SPIR-V → PS4 shader binary** step is not demonstrated. `opengnm-psbc` does not build at
  its current commit, so the shader path is unproven overall.
- The GL subset that Kodi needs (buffers, FBOs, state, `glReadPixels`) is still the largest
  unknown.
- Every GNM result reported by other projects is on firmware 9.00 or on a PS4 Pro. None is on
  6.72. Phase 1 test `t_gnm` checks this first.
- The license is consistent: GPL-2.0-or-later in `LICENSE.md`, license text unchanged in
  `LICENSE`. libc++ (Apache-2.0 WITH LLVM-exception) does not force GPLv3; OpenSSL 3.x does.

Everything hardware-related is still unverified. Nothing has been built or run on a console.
