# License

Copyright (C) 2026 the KodiPS4 contributors.

This project is free software: you can redistribute it and/or modify it under
the terms of the **GNU General Public License, version 2, or (at your option)
any later version**.

    SPDX-License-Identifier: GPL-2.0-or-later

The full text of version 2 of the license is in the file [LICENSE](LICENSE).
That file is the verbatim license text and must not be changed. The "or any
later version" grant is in this file, because the license text itself has no
place for it.

The Kodi source that this project builds on is also licensed
`GPL-2.0-or-later`. See <https://github.com/xbmc/xbmc/blob/master/LICENSE.md>.

## Why "or later" and not "version 2 only"

Two dependencies cannot be combined with a GPL-2.0-**only** program:

- OpenSSL 3.x, which is Apache-2.0 with no exception. The Free Software
  Foundation lists Apache-2.0 as incompatible with GPL version 2.
- GPL-3.0 code (Samba / libsmbclient), which is not compatible with GPL
  version 2.

Both are compatible with GPL version 3. The "or later" grant lets us use GPL
version 3 terms for the combined work. Without it, this project could not ship
OpenSSL or libsmbclient at all.

libc++ is **not** in that list. It is Apache-2.0 WITH LLVM-exception, and the
exception exists to permit combination with GPLv2 code.

The practical result: a distributed build that contains Apache-2.0 or GPL-3.0
parts is conveyed under **GPL-3.0-or-later**, even though each new file in this
repository says `GPL-2.0-or-later`. This is the same construction Kodi uses.

## Third-party code

New files in this repository carry `SPDX-License-Identifier: GPL-2.0-or-later`.
Third-party libraries keep their own licenses. The file `NOTICE` lists them.
See [docs/06-licensing.md](docs/06-licensing.md) for the analysis.

## No warranty

This program is distributed in the hope that it will be useful, but WITHOUT ANY
WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
PARTICULAR PURPOSE. See the GNU General Public License for more details.

## Not affiliated with Sony or Team Kodi

This is an unofficial project. It is not affiliated with, endorsed by, or
supported by Sony Interactive Entertainment or the XBMC Foundation. "Kodi" is a
trademark of the XBMC Foundation. "PlayStation" and "PS4" are trademarks of
Sony Interactive Entertainment.
