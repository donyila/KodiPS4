#!/bin/sh
# Run the host-only shader tests.
#
#   GLSLAYER=/path/to/glslangValidator ./run.sh        # SPIR-V only
#   PSBC=/path/to/opengnm-psbc GLSLAYER=... ./run.sh   # also produce PS4 binaries
#
# Exit status: 0 = PASS, 1 = FAIL, 2 = glslangValidator missing,
#              3 = BLOCKED (the SPIR-V -> PS4 back end was skipped or did not build).
#
# Needs: python3, a glslangValidator binary, network. Writes results.txt next to
# this script.
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)

: "${GLSLAYER:=glslangValidator}"

if ! command -v "$GLSLAYER" >/dev/null 2>&1; then
    echo "glslangValidator not found: set GLSLAYER to its path" >&2
    echo "official Linux release: https://github.com/KhronosGroup/glslang/releases" >&2
    exit 2
fi

# 1. transform unit tests (no network, no console)
if ! python3 "$HERE/test_transform.py"; then
    echo "transform tests FAILED: the corpus result would not be meaningful" >&2
    exit 1
fi
echo

# 2. corpus, flavour probes and optional back end
exec python3 "$HERE/runner.py"
