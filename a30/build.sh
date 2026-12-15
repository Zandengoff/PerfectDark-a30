#!/bin/sh
# Build the Perfect Dark PC port for the Miyoo A30 (GLES2 Fast3D).
#
#   sh a30/build.sh
#
# Uses the shared a30-toolchain:latest image and the common build wrapper in
# an external A30 build tree ($A30BUILD, default ../a30build).  Asset ID headers
# are generated on the host because the image has no project-specific asset
# tools; src/assets/ntsc-final is already present in this tree.
set -e
cd "$(dirname "$0")/.."

[ -d src/assets/ntsc-final ] || { echo "missing src/assets/ntsc-final" >&2; exit 1; }
./tools/gen_headers.sh

BUILD="${A30_BUILD_DIR:-$PWD/build/a30}"
A30_BUILD_DIR="$BUILD" \
A30_TARGETS='' \
A30_STRIP='pd:pd.stripped' \
    sh "${A30BUILD:-$PWD/../a30build}/run-cmake-build.sh"

echo "built $BUILD/pd"
