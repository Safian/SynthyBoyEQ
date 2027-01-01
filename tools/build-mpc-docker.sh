#!/bin/bash
# usage: tools/build-mpc-docker.sh ARCH SDK_DIR MPCKIT_DIR OUT_DIR DIST_DIR [--release]
# Cross-build and package test binaries; --release leaves out the test marks (see tools/release-mpc.sh). ARCH: both (XL and Key 61 in a single archive), arm64 or arm32.
# "both" builds into OUT_DIR/arm64 and OUT_DIR/arm32. Single-arch builds use OUT_DIR as before.
# SDK_DIR and MPCKIT_DIR come from tools/fetch-mpc-dependencies.py. The parameter table that the package is checked against is read
# from a native build of the same source in every run and never stored: a stored one goes out of date.
# EXTRA_TARGETS=test_MPCChoiceListHost also builds the test host of platform/MPC/SDKAdapter for the device (not packaged).
# Heavy: run through the buildslot gate. No device is touched.
set -euo pipefail
case "${1:-}" in -h|--help|"") sed -n '2,8p' "$0"; exit 0 ;; esac
[ $# -eq 5 ] || [[ $# -eq 6 && $6 == --release ]] || { sed -n '2,8p' "$0" >&2; exit 2; }
arch=$1
case "$arch" in arm64|arm32|both) ;; *) echo "ARCH must be both, arm64 or arm32" >&2; exit 2 ;; esac
sdk=$(cd "$2" && pwd)
kit=$(cd "$3" && pwd)
mkdir -p "$4" "$5"
out=$(cd "$4" && pwd)
dist=$(cd "$5" && pwd)
repo=$(cd "$(dirname "$0")/.." && pwd)
docker run --rm -i -v "$repo:/src:ro" -v "$sdk:/deps/sdk:ro" -v "$kit:/deps/mpckit:ro" -v "$out:/out" -v "$dist:/dist" \
  -e ARCH="$arch" -e RELEASE="${6:-}" -e EXTRA_TARGETS="${EXTRA_TARGETS:-}" debian:12-slim bash -seu <<'BUILD'
compilers=(g++)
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
  cmake --build "$build" --target synthyboyeq_mpc synthyboy_overlay_gpu $EXTRA_TARGETS --parallel 2
}
check_exports() {
  local so=$1 nm_bin=$2
  local allowed='^(VSTPluginMain|sbeq_bridge_(heartbeat|os_311|mode_track_edit|mode_other|popup_none|popup_qlinks|popup_other))$'
  local syms extra req
  syms="$("$nm_bin" -D --defined-only "$so" | awk '{print $NF}' | grep -v '^$' || true)"
  for req in VSTPluginMain sbeq_bridge_heartbeat sbeq_bridge_os_311 sbeq_bridge_mode_track_edit sbeq_bridge_mode_other sbeq_bridge_popup_none sbeq_bridge_popup_qlinks sbeq_bridge_popup_other; do
    grep -qx "$req" <<< "$syms" || { echo "Missing exported symbol $req in $so" >&2; exit 1; }
  done
  extra="$(grep -Ev "$allowed" <<< "$syms" || true)"
  [[ -z "$extra" ]] || { echo "Unexpected exported symbols in $so: $extra" >&2; exit 1; }
}
if [[ $ARCH == both ]]; then
  build_mpc_target /out/arm64 aarch64-linux-gnu
  check_exports /out/arm64/platform/MPC/SDKAdapter/synthyboyeq_mpc.so aarch64-linux-gnu-nm
  build_mpc_target /out/arm32 armv7-linux-gnueabihf
  check_exports /out/arm32/platform/MPC/SDKAdapter/synthyboyeq_mpc.so arm-linux-gnueabihf-nm
elif [[ $ARCH == arm64 ]]; then
  build_mpc_target /out aarch64-linux-gnu
  check_exports /out/platform/MPC/SDKAdapter/synthyboyeq_mpc.so aarch64-linux-gnu-nm
else
  build_mpc_target /out armv7-linux-gnueabihf
  check_exports /out/platform/MPC/SDKAdapter/synthyboyeq_mpc.so arm-linux-gnueabihf-nm
fi
cmake -S /src -B /tmp/table -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=OFF -DSYNTHYBOYEQ_BUILD_MPC_PLUGIN=ON \
  -DSYNTHYBOYEQ_ENABLE_MPCKIT_OVERLAY=OFF -DSYNTHYBOYEQ_MPC_SDK_DIR=/deps/sdk >/dev/null
cmake --build /tmp/table --target synthyboyeq_mpc --parallel 2
g++ -std=c++17 -O1 /deps/sdk/tools/host-sim/host_sim.cpp -o /tmp/host_sim -ldl
/tmp/host_sim /tmp/table/platform/MPC/SDKAdapter/synthyboyeq_mpc.so dump > /tmp/params.json
python3 -B /src/tools/package-mpc.py "$ARCH" /out /deps/mpckit /deps/sdk /dist /tmp/params.json $RELEASE
BUILD
