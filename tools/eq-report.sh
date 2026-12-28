#!/bin/bash
# usage: eq-report.sh [--report]   builds tools/eq-report in build-local/host and runs its sections in parallel.
# Prints Markdown tables; exit 1 when a row fails, unless --report is given.
set -euo pipefail
case "${1:-}" in
  --help|-h) sed -n '2,3p' "$0"; exit 0 ;;
  ""|--report) ;;
  *) sed -n '2,3p' "$0" >&2; exit 2 ;;
esac
cd "$(dirname "$0")/.."
root=$PWD
build="$root/build-local/host"
slot="${SBEQ_BUILDSLOT:-}"   # a script that takes a heavy command as arguments and limits how many run at once
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
[[ -f "$build/CMakeCache.txt" ]] || cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Release >"$work/log" || { cat "$work/log" >&2; exit 1; }
${slot:+bash "$slot"} cmake --build "$build" -j4 --target eq-report >"$work/log" 2>&1 || { cat "$work/log" >&2; exit 1; }
sections=($("$build/eq-report" --list))
pids=()
for section in "${sections[@]}"; do
  "$build/eq-report" --section "$section" ${1:-} >"$work/$section.md" 2>&1 &
  pids+=($!)
done
status=0
for i in "${!sections[@]}"; do
  code=0
  wait "${pids[$i]}" || code=$?
  cat "$work/${sections[$i]}.md"
  if (( code > 1 )); then echo "eq-report: section ${sections[$i]} ended with $code" >&2; status=1
  elif (( code )); then status=1; fi
done
count() { cat "$work"/*.md | grep -c "| $1 |\$" || true; }
printf "\n%s rows PASS, %s rows LIMIT, %s rows FAIL\n" "$(count PASS)" "$(count LIMIT)" "$(count FAIL)"
exit $status
