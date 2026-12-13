#!/usr/bin/env bash
# Build, link and package the upstream Mesa "glrun" probe from the PREBUILT
# orbis-ports/mesa-ps4 release bundle. This does not build Mesa.
#
#   tests/mesa-glrun/build.sh [build-dir]
#
# Inputs (environment, all optional if the defaults exist in this checkout):
#   MESA_BUNDLE      unpacked bundle root, e.g. /tmp/om/orbis-mesa-1a59cc147b54
#   MESA_SRC         Mesa source tree at the bundle's own commit (source of glrun.c)
#   ORBIS_COMPAT_DIR orbis-compat checkout at 3140784, with build/liborbis-compat.a
#   ORBIS_KIT_DIR    orbis-porting-kit checkout, for cmake/orbis-tls.ld
#   OO_PS4_TOOLCHAIN OpenOrbis SDK v0.5.4
#   LLVM_BIN         directory holding clang/clang++/ld.lld (LLVM 18)
#
# The link line is the one upstream glrun.sh uses, with two deliberate
# differences, both reported in docs/research/MESA_PS4_V1_BUILD_REPORT.md:
#   * the archives and headers come from the release bundle, not a Mesa build;
#   * the program is packaged here with the KodiPS4 PKG recipe, because the
#     "scripts/ps4/make-pkg.sh" that glrun.sh points at does not exist.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "${ROOT}/../.." && pwd)"
OUT="${1:-${ROOT}/out}"

MESA_BUNDLE="${MESA_BUNDLE:-/tmp/om/orbis-mesa-1a59cc147b54}"
MESA_SRC="${MESA_SRC:-${REPO}/env/mesa-ps4}"
ORBIS_COMPAT_DIR="${ORBIS_COMPAT_DIR:-${REPO}/env/orbis-compat-3140784}"
ORBIS_KIT_DIR="${ORBIS_KIT_DIR:-${REPO}/env/orbis-porting-kit}"
SDK="${OO_PS4_TOOLCHAIN:-${REPO}/env/oo_ps4_toolchain}"
LLVM_BIN="${LLVM_BIN:-${REPO}/env/llvm-18/bin}"

CLANG="${LLVM_BIN}/clang"
CLANGXX="${LLVM_BIN}/clang++"
TOOLS="${SDK}/bin/linux"

TITLE="Mesa glrun Test"
TITLE_ID="MESA00001"
CONTENT_ID="IV0000-MESA00001_00-MESAGLRUN0000001"
VERSION="01.00"
ARENA_MIB="${ARENA_MIB:-256}"

die() { echo "build: $*" >&2; exit 2; }
need() { [[ -e "$1" ]] || die "missing $1"; }

# ---------------------------------------------------------------- preconditions
need "${MESA_BUNDLE}/manifest.txt"
need "${MESA_BUNDLE}/include/EGL/egl.h"
BUILD_DIR_IN_BUNDLE="${MESA_BUNDLE}/build-orbis"
GALLIUM="$(echo "${BUILD_DIR_IN_BUNDLE}"/src/gallium/targets/dri/libgallium-*.a)"
for a in "${BUILD_DIR_IN_BUNDLE}/src/egl/libEGL.a" \
         "${BUILD_DIR_IN_BUNDLE}/src/mesa/glapi/es2api/libGLESv2.a" \
         "${BUILD_DIR_IN_BUNDLE}/src/mesa/glapi/es1api/libGLESv1_CM.a" \
         "${GALLIUM}" \
         "${BUILD_DIR_IN_BUNDLE}/src/amd/vulkan/libvulkan_radeon.a"; do
  need "${a}"
done
# util_compress and util_hash_crc32 are built from Mesa's vendored zlib and stay
# undefined without it. Upstream glrun.sh never hit this because its Mesa build
# directory resolves zlib differently; the bundle ships it as a subproject.
ZLIB="$(echo "${BUILD_DIR_IN_BUNDLE}"/subprojects/zlib-*/libz.a)"
need "${ZLIB}"
need "${MESA_SRC}/build-support/orbis/tools/glrun.c"
need "${ORBIS_COMPAT_DIR}/build/liborbis-compat.a"
need "${ORBIS_COMPAT_DIR}/optional/ps4_app.cpp"
need "${ORBIS_COMPAT_DIR}/optional/orbis_netlog.cpp"
need "${ORBIS_KIT_DIR}/cmake/orbis-tls.ld"
need "${TOOLS}/create-fself"
need "${TOOLS}/create-gp4"
need "${TOOLS}/PkgTool.Core"
need "${SDK}/lib/crt1.o"
need "${SDK}/samples/hello_world/sce_sys/about/right.sprx"
need "${SDK}/samples/hello_world/sce_module/libc.prx"

# The source that produced the bundle's archives and the source we compile must
# be the same revision. The manifest states it; the checkout must agree.
BUNDLE_MESA="$(sed -n 's/^mesa-commit=//p' "${MESA_BUNDLE}/manifest.txt")"
SRC_MESA="$(git -C "${MESA_SRC}" rev-parse HEAD 2>/dev/null || echo unknown)"
[[ "${BUNDLE_MESA}" == "${SRC_MESA}" ]] || \
  die "Mesa source ${SRC_MESA} is not the bundle's ${BUNDLE_MESA}"
BUNDLE_COMPAT="$(sed -n 's/^orbis-compat-commit=//p' "${MESA_BUNDLE}/manifest.txt")"
SRC_COMPAT="$(git -C "${ORBIS_COMPAT_DIR}" rev-parse HEAD 2>/dev/null || echo unknown)"
[[ "${BUNDLE_COMPAT}" == "${SRC_COMPAT}" ]] || \
  die "orbis-compat ${SRC_COMPAT} is not the bundle's ${BUNDLE_COMPAT}"

mkdir -p "${OUT}"

CFLAGS=(--target=x86_64-pc-freebsd12-elf --sysroot="${SDK}" -fPIC -funwind-tables
        -D__PS4__ -DPS4 -D__ORBIS__ -D_BSD_SOURCE=1
        -isysroot "${SDK}" -isystem "${ORBIS_COMPAT_DIR}/include" -isystem "${SDK}/include"
        -I"${MESA_BUNDLE}/include" -O2 -g)

STAMP="$(git -C "${REPO}" describe --tags --always --dirty 2>/dev/null || echo unknown)"

CXXFLAGS=(--target=x86_64-pc-freebsd12-elf --sysroot="${SDK}" -fPIC -funwind-tables
          -D__PS4__ -DPS4 -D__ORBIS__ -D_BSD_SOURCE=1 -O2
          -isysroot "${SDK}"
          -isystem "${SDK}/include/c++/v1"
          -isystem "${ORBIS_COMPAT_DIR}/include"
          -isystem "${SDK}/include"
          -include orbis_prefix.h
          -DNETLOG_HOST="\"${PS4_NETLOG_HOST:-192.168.100.1}\""
          -DNETLOG_PORT=${PS4_NETLOG_PORT:-18194}
          -DPS4_APP_STAMP="\"${STAMP}\"")

echo "== compile"
# -Dmain=glrun_main renames the probe's entry point at compile time, so the
# env-file shim in src/envfile.c can run first without an edit to glrun.c.
${CLANG} "${CFLAGS[@]}" -Dmain=glrun_main \
        -c "${MESA_SRC}/build-support/orbis/tools/glrun.c" -o "${OUT}/glrun.o"
# The console starts a title with no environment; this applies
# /data/orbis-env.txt so ORBIS_ARENA_MIB and MESA_LOG_LEVEL reach getenv().
${CLANG} "${CFLAGS[@]}" -c "${ROOT}/src/envfile.c" -o "${OUT}/envfile.o"
${CLANGXX} "${CXXFLAGS[@]}" -c "${ORBIS_COMPAT_DIR}/optional/ps4_app.cpp" -o "${OUT}/ps4_app.o"
${CLANGXX} "${CXXFLAGS[@]}" -c "${ORBIS_COMPAT_DIR}/optional/orbis_netlog.cpp" -o "${OUT}/orbis_netlog.o"

echo "== link"
${CLANG} --target=x86_64-pc-freebsd12-elf --sysroot="${SDK}" \
      -nostdlib -fuse-ld=lld -pie -Wl,-m,elf_x86_64 \
      -Wl,--script="${ORBIS_KIT_DIR}/cmake/orbis-tls.ld" -Wl,--eh-frame-hdr -Wl,--no-rosegment \
      -Wl,--error-limit=0 -Wl,--allow-multiple-definition \
      "${OUT}/glrun.o" "${OUT}/ps4_app.o" "${OUT}/orbis_netlog.o" "${OUT}/envfile.o" \
      -Wl,--start-group \
      "${BUILD_DIR_IN_BUNDLE}/src/egl/libEGL.a" \
      "${BUILD_DIR_IN_BUNDLE}/src/mesa/glapi/es2api/libGLESv2.a" \
      "${BUILD_DIR_IN_BUNDLE}/src/mesa/glapi/es1api/libGLESv1_CM.a" \
      "${GALLIUM}" "${ZLIB}" \
      -Wl,--whole-archive "${BUILD_DIR_IN_BUNDLE}/src/amd/vulkan/libvulkan_radeon.a" \
      -Wl,--no-whole-archive \
      -Wl,--end-group \
      -L"${ORBIS_COMPAT_DIR}/build" -lorbis-compat \
      -L"${SDK}/lib" -lc -lkernel -lc++ -lSceNet -lSceGnmDriver -lSceVideoOut \
      "${SDK}/lib/crt1.o" \
      -o "${OUT}/glrun.elf"

echo "== fself"
rm -f "${OUT}/eboot.bin"
OO_PS4_TOOLCHAIN="${SDK}" "${TOOLS}/create-fself" \
  -in="${OUT}/glrun.elf" -out="${OUT}/glrun.oelf" \
  --eboot "${OUT}/eboot.bin" --paid 0x3800000000000011 > /dev/null
need "${OUT}/eboot.bin"

echo "== package"
# The kit's packager is the one glrun.sh names; it also resolves the OpenSSL 1.x
# that PkgTool.Core dlopen()s and that Ubuntu 24.04 no longer ships.
python3 "${REPO}/app/tools/make_icon0.py" "${OUT}/icon0.png" "${REPO}/icon.png" > /dev/null
rm -f "${OUT}"/*.pkg "${OUT}"/MESA00001.pkg
OO_PS4_TOOLCHAIN="${SDK}" "${ORBIS_KIT_DIR}/scripts/ps4/make-pkg.sh" \
  --eboot "${OUT}/eboot.bin" --out-dir "${OUT}" \
  --title-id "${TITLE_ID}" --title "${TITLE}" --version "${VERSION}" \
  --content-label MESAGLRUN0000001 --icon "${OUT}/icon0.png" --sdk "${SDK}" \
  --extra "${SDK}/samples/hello_world/sce_sys/about/right.sprx:sce_sys/about/right.sprx"

PKG="${OUT}/${CONTENT_ID}.pkg"
need "${PKG}"

echo "== done"
echo "ELF   ${OUT}/glrun.elf ($(stat -c%s "${OUT}/glrun.elf") bytes)"
echo "EBOOT ${OUT}/eboot.bin ($(stat -c%s "${OUT}/eboot.bin") bytes)"
echo "PKG   ${PKG} ($(stat -c%s "${PKG}") bytes)"
echo "SHA256 $(sha256sum "${PKG}" | cut -d' ' -f1)"
echo "arena ORBIS_ARENA_MIB=${ARENA_MIB} (set on the console, not baked in)"
