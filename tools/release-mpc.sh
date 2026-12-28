#!/bin/bash
# usage: tools/release-mpc.sh SDK_DIR MPCKIT_DIR OPEN_MPC_TOOLS_DIR WORK_DIR
# Release archives of the committed tree, one for each architecture, in the Open MPC layout with an installer:
#   WORK_DIR/zips/SynthyBoyEQ-<version>-mpc-armv7.zip (Key 61) and -aarch64.zip (XL), with SHA256SUMS
# WORK_DIR must not exist: a release is never built on top of an earlier one. Builds the two architectures side by side, checks each
# with the SDK validator, converts them with sdk_release.py and checks the result with catalog_check.py.
# SBEQ_BUILDSLOT: gate script for heavy commands, optional. No device is touched and nothing is published.
set -euo pipefail
case "${1:-}" in -h|--help|"") sed -n '2,7p' "$0"; exit 0 ;; esac
[ $# -eq 4 ] || { sed -n '2,7p' "$0" >&2; exit 2; }
cd "$(dirname "$0")/.."
[ -z "$(git status --porcelain)" ] || { echo "Uncommitted changes: a release is built from a commit" >&2; exit 2; }
[ ! -e "$4" ] || { echo "$4 exists" >&2; exit 2; }
sdk=$1; kit=$2; open_mpc=$3
version=$(cat VERSION); commit=$(git rev-parse HEAD)
mkdir -p "$4/zips"; work=$(cd "$4" && pwd)
gate=(); [ -z "${SBEQ_BUILDSLOT:-}" ] || gate=(bash "$SBEQ_BUILDSLOT")
pids=()
for arch in arm32 arm64; do
  ${gate[@]+"${gate[@]}"} bash tools/build-mpc-docker.sh "$arch" "$sdk" "$kit" "$work/build-$arch" "$work/sdk-$arch" --release \
    </dev/null >"$work/build-$arch.log" 2>&1 & pids+=($!)
done
failed=0; for pid in "${pids[@]}"; do wait "$pid" || failed=1; done
[ $failed = 0 ] || { tail -n 15 "$work"/build-*.log >&2; exit 1; }
[ "$(git rev-parse HEAD)" = "$commit" ] && [ -z "$(git status --porcelain)" ] || { echo "The tree changed during the build" >&2; exit 1; }
for arch in arm32 arm64; do
  python3 -B "$open_mpc/sdk_release.py" "$work/sdk-$arch"/*.zip --version "$version" --id synthyboyeq --repo Safian/SynthyBoyEQ \
    --license AGPL-3.0-or-later -o "$work/zips"
done
for zip in "$work"/zips/*.zip; do
  python3 -B "$open_mpc/catalog_check.py" "$zip" --expect-id synthyboyeq --expect-repo Safian/SynthyBoyEQ --require-portable
done
(cd "$work/zips" && shasum -a 256 -- *.zip | tee SHA256SUMS)
echo "version $version, commit $commit, $work/zips"
