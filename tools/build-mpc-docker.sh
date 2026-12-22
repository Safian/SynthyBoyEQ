#!/bin/bash
# usage: tools/build-mpc-docker.sh ARCH SDK_DIR MPCKIT_DIR OUT_DIR DIST_DIR PARAMS_JSON
# Cross-build and package test binaries. ARCH: both (XL and Key 61 in a single archive), arm64 or arm32.
# "both" builds into OUT_DIR/arm64 and OUT_DIR/arm32. Single-arch builds use OUT_DIR as before.
# SDK_DIR and MPCKIT_DIR come from tools/fetch-mpc-dependencies.py. PARAMS_JSON is the host-sim dump.
# Heavy: run through the buildslot gate. No device is touched.
set -euo pipefail
case "${1:-}" in -h|--help|"") sed -n '2,6p' "$0"; exit 0 ;; esac
[ $# -eq 6 ] || { sed -n '2,6p' "$0" >&2; exit 2; }
arch=$1
case "$arch" in arm64|arm32|both) ;; *) echo "ARCH must be both, arm64 or arm32" >&2; exit 2 ;; esac
[ -s "$6" ] && [ -f "$6" ] || { echo "Missing host-sim parameter dump" >&2; exit 2; }
sdk=$(cd "$2" && pwd)
kit=$(cd "$3" && pwd)
mkdir -p "$4" "$5"
out=$(cd "$4" && pwd)
dist=$(cd "$5" && pwd)
params=$(cd "$(dirname "$6")" && pwd)/$(basename "$6")
repo=$(cd "$(dirname "$0")/.." && pwd)
docker run --rm -i -v "$repo:/src:ro" -v "$sdk:/deps/sdk:ro" -v "$kit:/deps/mpckit:ro" -v "$out:/out" -v "$dist:/dist" -v "$params:/params.json:ro" \
  -e ARCH="$arch" debian:12-slim bash -seu <<'BUILD'
compilers=()
if [[ $ARCH != arm32 ]]; then compilers+=(g++-aarch64-linux-gnu); fi
if [[ $ARCH != arm64 ]]; then compilers+=(g++-arm-linux-gnueabihf); fi
apt-get update -qq
apt-get install -y -qq --no-install-recommends git ca-certificates cmake ninja-build "${compilers[@]}" libdrm-dev python3 python3-pil python3-jsonschema file
git config --global --add safe.directory /deps/sdk
git config --global --add safe.directory /deps/mpckit
build_mpc_target() {
  local build=$1 toolchain=$2
  cmake -S /src -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    -DSYNTHYBOYEQ_DEV_LOG=OFF \
    -DSYNTHYBOYEQ_BUILD_MPC_PLUGIN=ON -DSYNTHYBOYEQ_ENABLE_MPCKIT_OVERLAY=ON \
    -DSYNTHYBOYEQ_MPC_SDK_DIR=/deps/sdk -DSYNTHYBOYEQ_MPCKIT_DIR=/deps/mpckit \
    -DCMAKE_TOOLCHAIN_FILE="/deps/mpckit/cmake/toolchains/$toolchain.cmake" -DMPCKIT_DRM_FLAT_INCLUDE=/usr/include/libdrm
  cmake --build "$build" --target synthyboyeq_mpc synthyboy_overlay_gpu --parallel 2
}
if [[ $ARCH == both ]]; then
  build_mpc_target /out/arm64 aarch64-linux-gnu
  build_mpc_target /out/arm32 armv7-linux-gnueabihf
elif [[ $ARCH == arm64 ]]; then
  build_mpc_target /out aarch64-linux-gnu
else
  build_mpc_target /out armv7-linux-gnueabihf
fi
python3 -B /src/tools/package-mpc.py "$ARCH" /out /deps/mpckit /deps/sdk /dist /params.json
BUILD
