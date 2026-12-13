#!/usr/bin/env python3
"""Check a PS4 ELF's dynamic imports against firmware export dumps.

    tests/mesa-glrun/check-imports.py <elf> [dump-dir]

dump-dir holds idc/ps4libdoc JSON dumps for one firmware, named
<firmware>_<module>.json (for example 672_libkernel.json). Symbols are
matched by name, which is how the console's loader resolves an undefined
dynamic symbol in a NEEDED module.

Exit code 0 only when every import is exported by one of the dumps.
"""
import json
import os
import subprocess
import sys


def dyn_undefined(elf):
    out = subprocess.run(["readelf", "--dyn-syms", "-W", elf],
                         check=True, capture_output=True, text=True).stdout
    names = []
    for line in out.splitlines():
        f = line.split()
        if len(f) >= 8 and f[6] == "UND":
            names.append(f[7].split("@")[0])
    return names


def exports(dump_dir):
    table = {}
    for name in sorted(os.listdir(dump_dir)):
        if not name.endswith(".json"):
            continue
        try:
            d = json.load(open(os.path.join(dump_dir, name), encoding="utf-8-sig"))
        except (ValueError, OSError):
            continue
        for mod in d.get("modules", []):
            for lib in mod.get("libraries", []):
                for sym in lib.get("symbols", []):
                    table.setdefault(sym["name"], set()).add(mod["name"])
    return table


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    elf = sys.argv[1]
    dump_dir = sys.argv[2] if len(sys.argv) > 2 else "/tmp"
    names = dyn_undefined(elf)
    table = exports(dump_dir)
    if not table:
        sys.exit("no firmware dumps in %s" % dump_dir)
    missing = []
    for n in names:
        owners = table.get(n)
        if owners:
            print("ok      %-55s %s" % (n, ",".join(sorted(owners))))
        else:
            print("MISSING %s" % n)
            missing.append(n)
    print("\n%d imports, %d missing" % (len(names), len(missing)))
    sys.exit(1 if missing else 0)


if __name__ == "__main__":
    main()
