# KodiPS4

Native port of Kodi Media Center to Sony PlayStation 4 (Orbis OS), packaged as an installable PKG.

**Status: Phase 0 (research and planning). No application code exists yet and no Kodi code has been modified.**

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

## Project rules

1. Do not assume that Linux APIs exist on Orbis OS. Check each one.
2. Do not assume that a PS4 library works. Test it on the console first.
3. Do not replace a Kodi component without a written technical reason.
4. Do not commit binaries, PKG files or build directories.
5. Keep each change small, documented and testable.
6. Make one Git commit per completed milestone.
7. Do not start the next phase before the current phase result is reported.

## Current phase result

Phase 0 is complete. The result is the feasibility report in
[docs/07-feasibility-report.md](docs/07-feasibility-report.md) and the roadmap in
[docs/08-roadmap.md](docs/08-roadmap.md).

**Short verdict:** the port is technically possible, but high risk. The likely blockers are
runtime GLSL compilation, the app memory category that Piglet requires, missing `dlopen`
for binary addons, and undocumented hardware video decode. Phase 4 (graphics) is the
go/no-go gate.
