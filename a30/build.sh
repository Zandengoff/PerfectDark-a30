#!/bin/sh
# ============================================================================
# Perfect Dark PC port -> Miyoo A30 cross build (GLES2 Fast3D).
#
# Configures and builds inside the a30-toolchain image, strips the binary to
# build/a30/pd.stripped and copies it over build/a30/pd.  Asset ID headers are
# generated on the host first because the image has no project-specific asset
# tools; src/assets/ntsc-final is already present in this tree.
#
# Requirements:
#   * Docker
#   * the a30-toolchain image (see a30/README.md)
#   * python3 on the host (tools/gen_headers.sh)
#
# Usage:
#   sh a30/build.sh                  # configure + build + strip
#   sh a30/build.sh --configure-only # configure step only
#   A30_BUILD_DIR=/tmp/pd-a30 sh a30/build.sh
# ============================================================================
set -eu

HERE="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
SRC_DIR="$(CDPATH= cd -- "${HERE}/.." && pwd)"
cd "${SRC_DIR}"

BUILD_DIR="${A30_BUILD_DIR:-${SRC_DIR}/build/a30}"
IMAGE="${A30_IMAGE:-a30-toolchain:latest}"
JOBS="${A30_JOBS:-$(nproc)}"
CONFIGURE_ONLY=0

if [ "${1:-}" = "--configure-only" ]; then
    CONFIGURE_ONLY=1
fi

command -v docker >/dev/null 2>&1 || { echo "docker not found" >&2; exit 2; }
docker image inspect "${IMAGE}" >/dev/null 2>&1 || {
    echo "missing Docker image '${IMAGE}'; see a30/README.md" >&2
    exit 2
}

[ -d src/assets/ntsc-final ] || { echo "missing src/assets/ntsc-final" >&2; exit 1; }
./tools/gen_headers.sh

if [ -d "${BUILD_DIR}" ] && grep -Rqs '/a30build/' "${BUILD_DIR}/CMakeCache.txt" "${BUILD_DIR}/CMakeFiles" 2>/dev/null; then
    echo "removing stale A30 build cache (external a30build paths)"
    rm -rf "${BUILD_DIR}"
fi

mkdir -p "${BUILD_DIR}"

echo "Perfect Dark Miyoo A30 build"
echo "  image:  ${IMAGE}"
echo "  source: ${SRC_DIR} -> /src"
echo "  build:  ${BUILD_DIR} -> /builddir"
echo "  jobs:   ${JOBS}"

docker run --rm \
    -v "${SRC_DIR}:/src" \
    -v "${BUILD_DIR}:/builddir" \
    -e CONFIGURE_ONLY="${CONFIGURE_ONLY}" \
    -e A30_JOBS="${JOBS}" \
    "${IMAGE}" \
    bash -lc '
        set -euo pipefail

        # The source tree is bind-mounted from the host, so its owner UID does
        # not match root inside the container.
        git config --global --add safe.directory /src

        # The toolchain, platform file and Khronos headers all come from the
        # mounted source tree.
        cmake -S /src -B /builddir -G Ninja \
            -DCMAKE_TOOLCHAIN_FILE=/src/a30/toolchain-a30.cmake \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
            -DCMAKE_C_COMPILER=arm-linux-gnueabihf-gcc \
            -DCMAKE_CXX_COMPILER=arm-linux-gnueabihf-g++ \
            -DMIYOO_A30=ON \
            -DA30_KHRONOS_INCLUDE=/src/a30/include

        if [ "${CONFIGURE_ONLY}" = "1" ]; then
            exit 0
        fi

        cmake --build /builddir -j"${A30_JOBS}"
        arm-linux-gnueabihf-strip -o /builddir/pd.stripped /builddir/pd
        cp /builddir/pd.stripped /builddir/pd
    '

# Docker runs as root and owns the bind-mounted build tree; hand it back.
docker run --rm -v "${BUILD_DIR}:/builddir" "${IMAGE}" \
    chown -R "$(id -u):$(id -g)" /builddir >/dev/null

if [ "${CONFIGURE_ONLY}" = "1" ]; then
    echo "configured ${BUILD_DIR}"
    exit 0
fi

echo "built ${BUILD_DIR}/pd"
