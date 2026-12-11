#!/usr/bin/env python3
"""Check a built PKG without a console.

Checks the PKG header, extracts the package tree with PkgTool.Core, pulls the
sce_sys metadata entries (param.sfo, icon0.png) out of the PKG itself, and
checks the CONTENT_ID in the header and in param.sfo against the identifier
rules that the console applies at install time.

Exit code 0 means every check passed.
"""

import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

PKG_MAGIC = 0x7F434E54
SFO_MAGIC = 0x46535000
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"
# create-fself writes a SELF image; the first four bytes are this magic.
SELF_MAGIC = b"\x4f\x15\x3d\x1d"

# CONTENT_ID layout checked by the console, character by character:
#   [A-Z]{2} [0-9]{4} '-' [A-Z]{4} [0-9]{5} '_' [0-9]{2} '-' [A-Z0-9]{16}
#                                     ^ chars 7..15 must equal TITLE_ID
CONTENT_ID_RE = re.compile(r"[A-Z]{2}[0-9]{4}-[A-Z]{4}[0-9]{5}_[0-9]{2}-[A-Z0-9]{16}")
TITLE_ID_RE = re.compile(r"[A-Z]{4}[0-9]{5}")
CONTENT_ID_LEN = 36
CONTENT_ID_FIELD = 0x24


def fail(message):
    raise SystemExit("FAIL: " + message)


def find_pkgtool():
    root = os.environ.get("OO_PS4_TOOLCHAIN", "/opt/OpenOrbis/PS4Toolchain")
    tool = Path(root) / "bin" / "linux" / "PkgTool.Core"
    if not tool.exists():
        raise SystemExit("PkgTool.Core not found at %s" % tool)
    env = dict(os.environ)
    env.setdefault("DOTNET_SYSTEM_GLOBALIZATION_INVARIANT", "1")
    return tool, env


def read_pkg_header(path):
    data = path.read_bytes()[:0x64]
    if len(data) < 0x64:
        raise SystemExit("PKG is too small")
    # 0x40 is the content ID field: 36 characters of text, NUL padded to 0x24.
    field = data[0x40:0x40 + CONTENT_ID_FIELD]
    return {
        "magic": struct.unpack(">I", data[0x00:0x04])[0],
        "type": struct.unpack(">I", data[0x04:0x08])[0],
        "files": struct.unpack(">I", data[0x0C:0x10])[0],
        "entries": struct.unpack(">I", data[0x10:0x14])[0],
        "content_id_field": field,
        "content_id": field[:CONTENT_ID_LEN].decode("ascii", "replace"),
        "content_id_padding": field[CONTENT_ID_LEN:],
    }


def sfo_string(data, offset, size):
    return data[offset:offset + size].split(b"\x00", 1)[0].decode("utf-8", "replace")


def parse_sfo(data):
    if len(data) < 20:
        return None
    magic, _version, key_start, data_start, count = struct.unpack("<IIIII", data[:20])
    if magic != SFO_MAGIC:
        return None
    result = {}
    for i in range(count):
        entry = 20 + i * 16
        key_off, fmt, length, _max_len, data_off = struct.unpack("<HHIII", data[entry:entry + 16])
        key = sfo_string(data, key_start + key_off, 64)
        raw = data[data_start + data_off:data_start + data_off + length]
        if fmt == 0x0404:
            result[key] = struct.unpack("<I", raw)[0]
        else:
            result[key] = sfo_string(raw, 0, len(raw))
    return result


def extract_entry(tool, env, pkg, index, out):
    result = subprocess.run([str(tool), "pkg_extractentry", str(pkg), str(index), str(out)],
                            env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if result.returncode != 0 or not out.exists() or out.stat().st_size == 0:
        return None
    return out.read_bytes()


def check_identifiers(header_cid, title_id, sfo_cid, pkg_name):
    """Apply the console rules that produce CE-32957-6 when they are broken."""
    problems = []

    print("Header CONTENT_ID:  %r" % header_cid)
    if len(header_cid) != CONTENT_ID_LEN:
        problems.append("header CONTENT_ID is %d characters, needs %d" % (len(header_cid), CONTENT_ID_LEN))
    if not CONTENT_ID_RE.fullmatch(header_cid):
        problems.append("header CONTENT_ID does not match [A-Z]{2}[0-9]{4}-[A-Z]{4}[0-9]{5}_[0-9]{2}-[A-Z0-9]{16}")
    if header_cid[6:7] not in "-" or header_cid[16:17] != "_" or header_cid[19:20] != "-":
        problems.append("header CONTENT_ID separators are wrong (need '-' at 6, '_' at 16, '-' at 19)")

    print("SFO CONTENT_ID:     %r" % sfo_cid)
    print("SFO TITLE_ID:       %r" % title_id)

    if header_cid != sfo_cid:
        problems.append("header CONTENT_ID and param.sfo CONTENT_ID differ")

    if len(title_id) != 9 or not TITLE_ID_RE.fullmatch(title_id):
        problems.append("TITLE_ID %r does not match [A-Z]{4}[0-9]{5}" % (title_id,))
    if len(sfo_cid) >= 16 and sfo_cid[7:16] != title_id:
        problems.append("CONTENT_ID characters 7..15 are not the TITLE_ID")
    if not pkg_name.startswith(header_cid + "."):
        problems.append("PKG file name does not start with the CONTENT_ID")

    if problems:
        for problem in problems:
            print("  BAD: %s" % problem)
        fail("content ID or title ID is not valid for install (CE-32957-6)")
    print("Identifiers: header, param.sfo and file name agree and follow the console rules")


def main():
    if len(sys.argv) < 2:
        raise SystemExit("usage: check_pkg.py <pkg> [content-id] [category]")
    pkg = Path(sys.argv[1])
    content_id = sys.argv[2] if len(sys.argv) > 2 else None
    category = sys.argv[3] if len(sys.argv) > 3 else "gd"

    if not pkg.exists():
        raise SystemExit("no such PKG: %s" % pkg)

    data = pkg.read_bytes()
    header = read_pkg_header(pkg)
    print("PKG:        %s" % pkg)
    print("Size:       %d bytes (%.2f MiB)" % (len(data), len(data) / 1048576.0))
    print("SHA-256:    %s" % hashlib.sha256(data).hexdigest())
    print("Magic:      0x%08X" % header["magic"])
    print("Type:       0x%08X" % header["type"])
    print("Entries:    %d" % header["entries"])

    if header["magic"] != PKG_MAGIC:
        fail("not a PKG file")
    if len(data) % 0x10000 != 0:
        fail("PKG size is not a multiple of 64 KiB")
    if header["content_id_padding"].strip(b"\x00"):
        fail("header CONTENT_ID field has data after the 36 characters")

    tool, env = find_pkgtool()
    tmp = Path(tempfile.mkdtemp(prefix="kodips4-pkg-"))
    try:
        # 1. The package tree must contain eboot.bin and a keystone.
        tree = tmp / "tree"
        subprocess.run([str(tool), "pkg_extract", str(pkg), str(tree)],
                       check=True, env=env, stdout=subprocess.DEVNULL)
        eboot = tree / "uroot" / "eboot.bin"
        if not eboot.exists():
            fail("eboot.bin is missing from the PKG")
        print("Contains:   eboot.bin           %d bytes" % eboot.stat().st_size)
        print("eboot SHA-256: %s" % hashlib.sha256(eboot.read_bytes()).hexdigest())
        if eboot.read_bytes()[:4] != SELF_MAGIC:
            fail("eboot.bin is not a SELF image, create-fself did not produce it")

        keystone = tree / "uroot" / "sce_sys" / "keystone"
        if not keystone.exists():
            fail("sce_sys/keystone is missing from the PKG")
        print("Contains:   sce_sys/keystone    %d bytes" % keystone.stat().st_size)

        # 1b. These three files must be inside the package. Without them the
        #     console installs the PKG and then refuses to start the app with
        #     "The data is corrupted" (see app/README.md).
        for rel in ("sce_module/libc.prx", "sce_module/libSceFios2.prx",
                    "sce_sys/about/right.sprx"):
            module = tree / "uroot" / rel
            if not module.exists() or module.stat().st_size == 0:
                fail("%s is missing from the PKG: the console wants it at launch "
                     "and reports 'The data is corrupted' without it" % rel)
            print("Contains:   %-20s %d bytes" % (rel, module.stat().st_size))

        # 2. param.sfo and icon0.png live in the PKG entry table, not in the
        #    PFS tree, so read the entries themselves.
        sfo = None
        have_icon = False
        for index in range(max(header["files"], 1)):
            blob = extract_entry(tool, env, pkg, index, tmp / ("entry_%02d.bin" % index))
            if not blob:
                continue
            if blob.startswith(PNG_MAGIC):
                have_icon = True
                icon_size = struct.unpack(">II", blob[16:24])
                print("Contains:   icon0.png           %d bytes, %dx%d (entry %d)"
                      % (len(blob), icon_size[0], icon_size[1], index))
                if icon_size != (512, 512):
                    fail("icon0.png is %dx%d, the console wants 512x512" % icon_size)
                continue
            parsed = parse_sfo(blob)
            if parsed is None and blob[:1] == b"\x00":
                parsed = parse_sfo(blob[1:])
            if parsed is not None:
                sfo = parsed
                print("Contains:   param.sfo           %d bytes (entry %d)" % (len(blob), index))

        if sfo is None:
            fail("param.sfo is missing from the PKG")
        if not have_icon:
            fail("icon0.png is missing from the PKG")

        print("TITLE:      %s" % sfo.get("TITLE"))
        print("VERSION:    %s" % sfo.get("VERSION"))
        print("APP_VER:    %s" % sfo.get("APP_VER"))
        print("CATEGORY:   %s" % sfo.get("CATEGORY"))
        print("APP_TYPE:   %s" % sfo.get("APP_TYPE"))
        print("ATTRIBUTE:  %s" % sfo.get("ATTRIBUTE"))
        print("ATTRIBUTE2: %s" % sfo.get("ATTRIBUTE2"))
        print("FORMAT:     %s" % sfo.get("FORMAT"))
        print("SYSTEM_VER: %s" % sfo.get("SYSTEM_VER"))

        known = {"APP_TYPE", "APP_VER", "ATTRIBUTE", "CATEGORY", "CONTENT_ID",
                 "DOWNLOAD_DATA_SIZE", "FORMAT", "ATTRIBUTE2", "SYSTEM_VER",
                 "TITLE", "TITLE_ID", "VERSION"}
        extra = sorted(set(sfo) - known)
        if extra:
            print("Other fields: %s" % ", ".join(extra))

        if sfo.get("CATEGORY") != category:
            fail("CATEGORY is %s, expected %s" % (sfo.get("CATEGORY"), category))
        if content_id and sfo.get("CONTENT_ID") != content_id:
            fail("CONTENT_ID in param.sfo is %s, expected %s" % (sfo.get("CONTENT_ID"), content_id))

        # 3. The header and param.sfo must name the same valid content.
        check_identifiers(header["content_id"], sfo.get("TITLE_ID", ""),
                          sfo.get("CONTENT_ID", ""), pkg.name)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print("RESULT: PKG structure, metadata and identifiers OK")


if __name__ == "__main__":
    main()
