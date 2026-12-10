#!/usr/bin/env python3
"""Check a built PKG without a console.

Checks the PKG header, extracts the package tree with PkgTool.Core, and pulls
the sce_sys metadata entries (param.sfo, icon0.png) out of the PKG itself.
Exit code 0 means every check passed.
"""

import hashlib
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

PKG_MAGIC = 0x7F434E54
SFO_MAGIC = 0x46535000
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"


def find_pkgtool():
    root = os.environ.get("OO_PS4_TOOLCHAIN", "/opt/OpenOrbis/PS4Toolchain")
    tool = Path(root) / "bin" / "linux" / "PkgTool.Core"
    if not tool.exists():
        raise SystemExit("PkgTool.Core not found at %s" % tool)
    env = dict(os.environ)
    env.setdefault("DOTNET_SYSTEM_GLOBALIZATION_INVARIANT", "1")
    return tool, env


def read_pkg_header(path):
    data = path.read_bytes()[:0x40]
    if len(data) < 0x10:
        raise SystemExit("PKG is too small")
    return {
        "magic": struct.unpack(">I", data[0x00:0x04])[0],
        "type": struct.unpack(">I", data[0x04:0x08])[0],
        "files": struct.unpack(">I", data[0x08:0x0C])[0],
        "entries": struct.unpack(">I", data[0x0C:0x10])[0],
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


def main():
    if len(sys.argv) < 2:
        raise SystemExit("usage: check_pkg.py <pkg> [content-id]")
    pkg = Path(sys.argv[1])
    content_id = sys.argv[2] if len(sys.argv) > 2 else None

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
        raise SystemExit("FAIL: not a PKG file")
    if len(data) % 0x10000 != 0:
        raise SystemExit("FAIL: PKG size is not a multiple of 64 KiB")

    tool, env = find_pkgtool()
    tmp = Path(tempfile.mkdtemp(prefix="kodips4-pkg-"))
    try:
        # 1. The package tree must contain eboot.bin and a keystone.
        tree = tmp / "tree"
        subprocess.run([str(tool), "pkg_extract", str(pkg), str(tree)],
                       check=True, env=env, stdout=subprocess.DEVNULL)
        eboot = tree / "uroot" / "eboot.bin"
        if not eboot.exists():
            raise SystemExit("FAIL: eboot.bin is missing from the PKG")
        print("Contains:   eboot.bin           %d bytes" % eboot.stat().st_size)
        print("eboot SHA-256: %s" % hashlib.sha256(eboot.read_bytes()).hexdigest())

        keystone = tree / "uroot" / "sce_sys" / "keystone"
        if not keystone.exists():
            raise SystemExit("FAIL: sce_sys/keystone is missing from the PKG")
        print("Contains:   sce_sys/keystone    %d bytes" % keystone.stat().st_size)

        # 2. param.sfo and icon0.png live in the PKG entry table, not in the
        #    PFS tree, so read the entries themselves.
        sfo = None
        have_icon = False
        for index in range(max(header["entries"], 1)):
            blob = extract_entry(tool, env, pkg, index, tmp / ("entry_%02d.bin" % index))
            if not blob:
                continue
            if blob.startswith(PNG_MAGIC):
                have_icon = True
                print("Contains:   icon0.png           %d bytes (entry %d)" % (len(blob), index))
                continue
            parsed = parse_sfo(blob[0:4] == b"PSF\x00" and blob or blob)
            if parsed is None and blob[:1] == b"\x00":
                parsed = parse_sfo(blob[1:])
            if parsed is not None:
                sfo = parsed
                print("Contains:   param.sfo           %d bytes (entry %d)" % (len(blob), index))

        if sfo is None:
            raise SystemExit("FAIL: param.sfo is missing from the PKG")
        if not have_icon:
            raise SystemExit("FAIL: icon0.png is missing from the PKG")

        print("TITLE:      %s" % sfo.get("TITLE"))
        print("TITLE_ID:   %s" % sfo.get("TITLE_ID"))
        print("VERSION:    %s" % sfo.get("VERSION"))
        print("APP_VER:    %s" % sfo.get("APP_VER"))
        print("CONTENT_ID: %s" % sfo.get("CONTENT_ID"))
        print("CATEGORY:   %s" % sfo.get("CATEGORY"))

        if content_id and sfo.get("CONTENT_ID") != content_id:
            raise SystemExit("FAIL: CONTENT_ID is %s, expected %s" % (sfo.get("CONTENT_ID"), content_id))
        if sfo.get("CATEGORY") != "gd":
            raise SystemExit("FAIL: CATEGORY is not gd")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print("RESULT: PKG structure and metadata OK")


if __name__ == "__main__":
    main()
