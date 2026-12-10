# 6. Licensing

Not legal advice. This is the technical reading of each license, with the concrete
obligations for a PKG that we distribute.

## 6.1 Kodi

- License: **GPL-2.0-or-later** (`LICENSES/GPL-2.0-or-later`).
- Distribution of the PKG is distribution of a GPL work. We must give every recipient the
  **complete corresponding source**, including our platform layer, the exact build scripts
  and any patches. The GPL applies because the binary is built from Kodi sources plus our
  glue — it is one program, statically linked.
- Our new files must carry `GPL-2.0-or-later` SPDX headers, like every other Kodi file, or
  GPL-2.0+ compatible terms. A more restrictive license on the platform layer would make
  the binary undistributable.
- "or later" matters: it lets us combine Kodi with GPLv3 code (Samba, if we used it) and
  makes the whole work GPLv3 in that case.

## 6.2 Kodi name and logo

The **code** license and the **trademark** are separate. The XBMC Foundation distribution
policy says a distribution that uses the Kodi name or logo must:

- charge no fee and not be tied to a purchase,
- collect no personal data,
- keep the same license as the official distribution.

A free, non-commercial PS4 port that ships source and keeps GPL-2.0-or-later satisfies
this. Using the wordmark in the app icon and package name is a judgement call; the safe
option is to present it as "Kodi (unofficial PS4 build)" and state clearly that the project
is not affiliated with Team Kodi.

## 6.3 Dependencies

| Library | License | Compatible with GPL-2.0-or-later? | Obligation for us |
|---|---|---|---|
| FFmpeg | LGPL-2.1+ by default; GPL-2.0+ if `--enable-gpl` | Yes | Ship FFmpeg source and our configure line. If we enable `--enable-gpl` the binary is GPL, which is fine because Kodi is already GPL. **Never** `--enable-nonfree` (e.g. `--enable-openssl` with old FFmpeg, or fdk-aac): that makes the binary unredistributable |
| libass | ISC | Yes | Keep copyright notice |
| FreeType | FTL or GPLv2 | Yes | Keep `FTL.TXT` |
| FriBidi | LGPL-2.1+ | Yes | Source available |
| HarfBuzz | MIT | Yes | Notice |
| Fontconfig | MIT-like | Yes | Notice |
| SQLite | Public domain | Yes | None |
| libcurl | MIT-like | Yes | Notice |
| OpenSSL | Apache-2.0 | **Yes, because Kodi is "or later"** (GPLv3 is Apache-2.0 compatible; GPLv2-only would not be) | Notice, and mark the work as GPLv3 if Apache-2.0 code is combined. This is worth a note in `NOTICE` |
| Samba / libsmbclient | GPL-3.0 | Yes, via "or later" — the combined work becomes GPL-3.0 | Full source; this is the main reason to prefer libsmb2 |
| libsmb2 | LGPL-2.1+ | Yes | Library source and the ability to relink — satisfied by shipping source |
| libnfs | LGPL-2.1+ | Yes | Same |
| TagLib | LGPL-2.1 / MPL | Yes | Source |
| Exiv2 | GPL-2.0+ | Yes | Source |
| spdlog / fmt | MIT | Yes | Notice |
| PCRE2 | BSD-3 | Yes | Notice |
| zlib | zlib | Yes | Notice |
| libdvdread/libdvdnav | GPL-2.0+ | Yes | Source; we may drop them |
| musl (OpenOrbis fork) | MIT | Yes | Notice |
| libcxx (LLVM) | Apache-2.0 with LLVM exception | Yes | Notice |
| OpenOrbis toolchain | GPL-3.0 (the tools) | Tools are not part of our binary | None for output; but we must publish our changes if we fork the tools |
| Vazirmatn font (proposed) | SIL OFL 1.1 | Yes, as a separate work | Keep the OFL text, do not modify the font without renaming |

## 6.4 Sony code — hard line

- We link only against **stub libraries** that resolve to modules already on the console.
  No Sony binary is in our package. That is the same arrangement every OpenOrbis homebrew
  uses.
- We **must not** bundle `libScePigletv2VSH.sprx` or `libSceShaccVSH.sprx`. Those are
  proprietary Sony files from devkit firmware. Bundling them would be redistribution of
  Sony code, and it may also be circumvention of a technical protection measure.
- We must not ship keys, decrypted content, or patched system modules.

## 6.5 Consequences for the repository

1. `LICENSE` at the root: GPL-2.0-or-later text.
2. Every new source file: `SPDX-License-Identifier: GPL-2.0-or-later`.
3. A `NOTICE` file listing third-party libraries, versions, licenses and patches.
4. A release must publish the corresponding source for the exact binary: tag, build
   scripts, patches, and the FFmpeg configure line.
5. No binaries, PKG files or build trees in Git (see `.gitignore`). Releases attach the
   PKG; the source lives in the tag.
6. `docs/decisions/` must record any addition of a new dependency, with its license.
