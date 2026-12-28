#!/bin/bash
# usage: rtsan.sh   runs the audio path (eq-report --realtime) under Clang's RealtimeSanitizer and reports every violation.
# Uses a Homebrew llvm of version 20 or newer, else a Docker image with clang 20 (built on the first run).
# Log: build-local/rtsan/rtsan.log. Exit 0 only when the sanitizer is proven active and nothing is reported.
set -euo pipefail
case "${1:-}" in
  --help|-h) sed -n '2,4p' "$0"; exit 0 ;;
  "") ;;
  *) sed -n '2,4p' "$0" >&2; exit 2 ;;
esac
cd "$(dirname "$0")/.."
root=$PWD
out="$root/build-local/rtsan"
mkdir -p "$out"
slot="${SBEQ_BUILDSLOT:-}"   # a script that takes a heavy command as arguments and limits how many run at once
# $1 source tree, $2 build directory, $3 compiler
run='set -eu
cmake -S "$1" -B "$2/build" -DCMAKE_CXX_COMPILER="$3" -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-fsanitize=realtime -g -fno-omit-frame-pointer" >"$2/configure.log"
cmake --build "$2/build" -j4 --target eq-report >"$2/build.log" 2>&1 || { cat "$2/build.log" >&2; exit 1; }
export RTSAN_OPTIONS=halt_on_error=false:print_stats_on_exit=true
"$2/build/eq-report" --realtime-canary >"$2/canary.log" 2>&1 || true
grep -q "RealtimeSanitizer" "$2/canary.log" || { echo "rtsan: the canary was not reported, the sanitizer is not active" >&2; exit 1; }
"$2/build/eq-report" --realtime >"$2/rtsan.log" 2>&1 || echo "rtsan: the stress ended with $?" >>"$2/rtsan.log"'

llvm=$(brew --prefix llvm 2>/dev/null || true)
if [[ -x "$llvm/bin/clang++" ]] && (( $("$llvm/bin/clang++" -dumpversion | cut -d. -f1) >= 20 )); then
  ${slot:+bash "$slot"} bash -c "$run" rtsan "$root" "$out" "$llvm/bin/clang++"
else
  command -v docker >/dev/null || { echo "rtsan: needs llvm 20 or newer, or docker" >&2; exit 1; }
  image=sbeq-rtsan:20
  if ! docker image inspect "$image" >/dev/null 2>&1; then
    ${slot:+bash "$slot"} docker build -t "$image" - >"$out/image.log" 2>&1 <<'DOCKERFILE' || { tail -30 "$out/image.log" >&2; exit 1; }
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates wget cmake make g++ \
 && wget -qO /etc/apt/trusted.gpg.d/llvm.asc https://apt.llvm.org/llvm-snapshot.gpg.key \
 && echo "deb http://apt.llvm.org/bookworm/ llvm-toolchain-bookworm-20 main" >/etc/apt/sources.list.d/llvm.list \
 && apt-get update && apt-get install -y --no-install-recommends clang-20 llvm-20 libclang-rt-20-dev
ENV ASAN_SYMBOLIZER_PATH=/usr/bin/llvm-symbolizer-20
DOCKERFILE
  fi
  ${slot:+bash "$slot"} docker run --rm --cpus 4 -v "$root:/src:ro" -v "$out:/out" "$image" bash -c "$run" rtsan /src /out clang++-20
fi

grep '^realtime:' "$out/rtsan.log" || true
violations=$(grep -c 'ERROR: RealtimeSanitizer' "$out/rtsan.log" || true)
if (( violations )); then
  cat "$out/rtsan.log"
  echo "rtsan: $violations violations, see $out/rtsan.log"
  exit 1
fi
grep -q "^realtime: .* callbacks, 0 refused" "$out/rtsan.log" && ! grep -q "^rtsan: the stress ended" "$out/rtsan.log" || { cat "$out/rtsan.log" >&2; exit 1; }
echo "rtsan: no violation"
