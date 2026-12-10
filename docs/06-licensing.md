# 6. Licensing

**This is not legal advice.** It is a technical reading of each license, with the
obligations we can see for a PKG that we distribute. Anything that needs a lawyer is
listed in [6.8](#68-what-this-document-does-not-decide).

Sources are listed at the end. Each claim below is either a quote from a license, a
statement from the Free Software Foundation (FSF), or a fact from the upstream project.

## 6.1 The license of this project

| Item | Value |
|---|---|
| Kodi's license (upstream) | `GPL-2.0-or-later` — stated in `LICENSE.md` and `LICENSES/GPL-2.0-or-later` in the Kodi repo |
| License of new files here | `GPL-2.0-or-later` (SPDX header in every file) |
| `LICENSE` (root) | Verbatim GNU GPL version 2 text. It is not edited, because the license text says that changing it is not allowed. |
| `LICENSE.md` (root) | States the version, the "or later" grant, and the SPDX identifier |

**The Phase 0 inconsistency and its fix.** Phase 0 shipped a root `LICENSE` that held only
the GPLv2 text. That reads as "GPL-2.0-only", which contradicts `docs/06` and every Kodi
file, which say "or later". A license text file cannot carry the "or later" sentence, so the
grant now lives in `LICENSE.md` and the text stays untouched in `LICENSE`. This is the same
split that Kodi uses (`LICENSE.md` for the statement, `LICENSES/` for the texts).

### What we must do when we distribute a PKG

1. Give every recipient the complete corresponding source for the exact binary: our
   platform layer, patches, build scripts, the dependency versions and the FFmpeg
   configure line.
2. Keep the same license for the combined work. A stricter license on our platform files
   would make the binary undistributable.
3. Publish the source at the same place as the binary (GPLv2 §3, GPLv3 §6).

## 6.2 Why "or later" is required

Two dependencies are incompatible with GPL version 2 alone:

| License | With GPL-2.0-only | With GPL-2.0-or-later |
|---|---|---|
| Apache-2.0 | **Incompatible.** The FSF cites the patent-termination and indemnification terms. The Apache Foundation agrees the FSF never accepted it. | **Compatible**: the FSF says "Any GNU license, version N, subsumes the Apache 2.0 license provided N is at least 3". The combined work is GPLv3. |
| GPL-3.0 | **Incompatible.** The FSF says "GPLv3 is not compatible with GPLv2 by itself". | **Compatible** through the "or later" option: the combined work is GPLv3. |
| LGPL-2.1 | Compatible (LGPL-2.1 §3 allows GPLv2 terms). | Compatible. |
| LGPL-3.0 | **Incompatible with GPLv2-only.** | Compatible through GPLv3. |

So the "or later" grant is not a formality. Without it, OpenSSL 3.x (Apache-2.0) and
libsmbclient (LGPL-3.0-or-later, and GPL-3.0-or-later parts in Samba) could not be shipped.

**Statement we can support:** a build that contains Apache-2.0 or GPL-3.0 code is conveyed
under GPL-3.0-or-later. We do not claim that GPLv2 alone can cover such a build.

## 6.3 Dependency licenses

Column "PS4 status" comes from [03-dependencies.md](03-dependencies.md).

| Library | License (upstream) | Combine with GPL-2.0-or-later? | Obligation for us |
|---|---|---|---|
| FFmpeg | LGPL-2.1-or-later by default; GPL-2.0-or-later if built with `--enable-gpl` | Yes | Ship the FFmpeg source and our `configure` line. Never use `--enable-nonfree`. That flag makes the binary unredistributable, and any component that needs it must be left out. |
| libass | ISC | Yes | Keep the copyright notice |
| FreeType | FTL or GPL-2.0-or-later (dual) | Yes | Keep `FTL.TXT`; we use the FTL option |
| FriBidi | LGPL-2.1-or-later | Yes | Ship the library source |
| HarfBuzz | MIT (old `COPYING`), "MIT-like" | Yes | Notice |
| Fontconfig | MIT-like | Yes | Notice |
| SQLite | Public domain | Yes | None |
| libcurl | curl license (MIT-like) | Yes | Notice |
| OpenSSL 3.x | Apache-2.0 | Yes, **through GPLv3** | Notice; the combined binary is GPLv3. Do not use OpenSSL 1.1.x, whose old license is GPL-incompatible. |
| Samba (suite) | GPL-3.0-or-later for most files | Yes, **through GPLv3** | Full source of the files we use |
| libsmbclient | LGPL-3.0-or-later | Yes, **through GPLv3** | Source, plus the ability to relink the library (LGPL §4). A static link needs the object files or the source and build scripts. |
| libsmb2 | LGPL-2.1-or-later | Yes | Source and relink ability |
| libnfs | LGPL-2.1-or-later | Yes | Same |
| TagLib | LGPL-2.1-or-later / MPL-2.0 | Yes | Source |
| Exiv2 | GPL-2.0-or-later | Yes | Source |
| spdlog, fmt | MIT | Yes | Notice |
| PCRE2 | BSD-3-Clause | Yes | Notice |
| zlib | zlib license | Yes | Notice |
| libdvdread, libdvdnav | GPL-2.0-or-later | Yes | Source; we may drop them (no optical drive) |
| musl (OpenOrbis fork) | MIT | Yes | Notice |
| libc++ (LLVM) | Apache-2.0 WITH LLVM-exception | Yes | Notice. The LLVM exception removes the main GPLv2 conflict, but the Apache-2.0 base still points us at GPLv3 for the combined binary. |
| glslang (proposed, see [10](10-shader-feasibility.md)) | BSD-3-Clause for the core; Apache-2.0 for some helper parts | Yes | Notice |
| Mesa (proposed, via `opengnm-psbc`) | MIT | Yes | Notice |
| `opengnm`, `opengnm-psbc`, `vulkan-ps4` (proposed) | MIT | Yes | Notice |
| `PS4GL_GNM` (proposed) | MIT | Yes | Notice |
| OpenOrbis toolchain (build only) | GPL-3.0 for the tools | Not part of our binary | Publish our changes if we fork the tools. The GPL FAQ says the output of a program is not covered by the program's license unless the output contains the program's code. |
| Vazirmatn font (proposed) | SIL OFL 1.1 | Yes, as a separate work | Keep the OFL text. Rename the font if we modify it. |

### Corrections to the Phase 0 table

| Phase 0 said | Correct position | Effect |
|---|---|---|
| "Samba / libsmbclient — GPL-3.0" | Samba is mostly GPL-3.0-or-later; **libsmbclient itself is LGPL-3.0-or-later** (distributions record "GPL-3.0-or-later AND LGPL-3.0-or-later" for the package) | Both are fine through GPLv3. libsmbclient adds the LGPL relink duty, not the full GPLv3 duty, on the library itself. |
| "OpenSSL Apache-2.0 — mark the work GPLv3 if Apache-2.0 code is combined" | Correct, but it applies to **any** Apache-2.0 part, including libc++, so the GPLv3 statement is not conditional in practice | Say "GPL-3.0-or-later" for distributed binaries |
| "`LICENSE` at the root contains GPL-2.0-or-later text" | A license text cannot contain the "or later" sentence | `LICENSE` (text) + `LICENSE.md` (grant) |

## 6.4 Sony code — the hard line

- We link only against **stub libraries**. A stub resolves to a module that is already on the
  console. No Sony binary is inside our package. Every OpenOrbis project works this way.
- We **must not** bundle `libScePigletv2VSH.sprx` or `libSceShaccVSH.sprx`. These are
  proprietary Sony files from devkit firmware. Bundling them means redistributing Sony code.
- We must not ship keys, decrypted content, or patched system modules.
- `opengnm`, `opengnm-psbc` and `PS4GL_GNM` are MIT-licensed original code. They call
  firmware entry points; they do not contain Sony code. This is a different situation from
  bundling the Sony modules, and it is the reason those projects are acceptable.

**Uncertainty we record:** whether calling firmware entry points that Sony does not document
is permitted by the console's terms of use is a question for a lawyer, not for this
document. We do not claim that it is permitted.

## 6.5 Kodi name and logo

The code license and the trademark are separate. The XBMC Foundation distribution policy
says a distribution that uses the Kodi name or logo must charge no fee, not be tied to a
purchase, collect no personal data, and keep the same license as the official distribution.

A free, non-commercial PS4 port that ships source under GPL-2.0-or-later meets this. The safe
presentation is "Kodi (unofficial PS4 build)", with a clear statement that the project is not
affiliated with Team Kodi.

## 6.6 Repository rules that follow from this

1. Every new source file starts with `SPDX-License-Identifier: GPL-2.0-or-later`.
2. `NOTICE` lists every third-party library, its version, its license and our patches.
3. A release publishes the corresponding source for the exact binary: tag, build scripts,
   patches, FFmpeg configure line, and the shader build inputs (see 6.7).
4. No binaries, PKG files or build trees in Git (`.gitignore`). Releases attach the PKG; the
   source lives in the tag.
5. `docs/decisions/` records every new dependency with its license before it is added.

## 6.7 A new question: are compiled shaders "source"?

The graphics plan in [10](10-shader-feasibility.md) precompiles GLSL into GPU binaries at
build time. GPLv2 §3 asks for "the preferred form of the work for making modifications",
which is the GLSL text, not the GPU binary. Our answer:

- Ship the GLSL inputs, the `#define` prefix used for each variant, the hash index and the
  tool sources that produce the binaries from them.
- Ship the GPU binaries as build outputs, with a script that regenerates them.

That keeps the "preferred form" available. We do not claim that shipping only GPU binaries
would be sufficient.

## 6.8 What this document does not decide

- Whether Apache-2.0 and GPL-2.0-or-later combination needs a lawyer's sign-off for a
  public release. The FSF position is clear; our reading of it is not advice.
- Whether the console terms of use permit the use of undocumented firmware calls.
- Whether the OFL font may be embedded in a UI skin without a renaming discussion (we do not
  modify the font, so this is low risk).
- Whether a stub library that mirrors a Sony header layout is itself a derivative work. This
  is the same question every OpenOrbis project faces and none has settled publicly.

## Sources

- <https://github.com/xbmc/xbmc/blob/master/LICENSE.md>
- <https://github.com/xbmc/xbmc/blob/master/LICENSES/README.md>
- <https://www.gnu.org/licenses/license-compatibility>
- <https://www.gnu.org/licenses/gpl-faq.html#AllCompatibility>
- <https://www.gnu.org/licenses/gpl-faq.html>
- <https://www.apache.org/licenses/GPL-compatibility.html>
- <https://www.gnu.org/licenses/quick-guide-gplv3>
- <https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain> (GPL-3.0)
- <https://packages.fedoraproject.org/pkgs/samba/libsmbclient> (license field)
- <https://github.com/PS4-OpenGNM/opengnm-psbc> (MIT)
- <https://github.com/OpenOrbis/musl> (MIT)
