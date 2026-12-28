#!/bin/bash
# usage: eq-accuracy.sh   prints how far the EQ filters are from their analog prototypes (tables of docs/engineering/eq-reference.md)
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cmake -S . -B "$work/build" >/dev/null
includes=()
for dir in modules/*/include; do includes+=("-I$dir"); done
while IFS= read -r file; do includes+=("-I$(dirname "$(dirname "$file")")"); done < <(find "$work/build" -name ParameterContract.h)
c++ -std=c++17 -O2 -Wall -Wextra "${includes[@]}" tools/eq-accuracy.cpp -o "$work/eq-accuracy"
"$work/eq-accuracy"
