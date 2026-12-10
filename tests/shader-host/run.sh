#!/bin/sh
# Run the host-only shader conversion test.
#
#   GLSLAYER=/path/to/glslangValidator ./run.sh        # SPIR-V only
#   PSBC=/path/to/opengnm-psbc GLSLAYER=... ./run.sh   # also produce PS4 binaries
#
# Needs: python3, curl-free (uses urllib), a glslangValidator binary, network.
# Writes results.txt next to this script.
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)

: "${GLSLAYER:=glslangValidator}"

if ! command -v "$GLSLAYER" >/dev/null 2>&1; then
    echo "glslangValidator not found: set GLSLAYER to its path" >&2
    echo "official Linux release: https://github.com/KhronosGroup/glslang/releases" >&2
    exit 2
fi

exec python3 "$HERE/runner.py"
