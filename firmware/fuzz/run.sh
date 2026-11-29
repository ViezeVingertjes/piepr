#!/usr/bin/env bash
# Builds and runs one libFuzzer target against the libraries in lib/.
#   fuzz/run.sh <target> [seconds=30]     a target is a fuzz_<target>.c file here
# Needs clang. Findings (crash-*/leak-*) are written to fuzz/build/.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
targets="$(cd "$here" && printf '%s\n' fuzz_*.c | sed -e 's/^fuzz_//' -e 's/\.c$//' | tr '\n' ' ')"
target="${1:?usage: fuzz/run.sh <target> [seconds]; targets: $targets}"
[ -f "$here/fuzz_$target.c" ] || { echo "no such target: $target (targets: $targets)" >&2; exit 1; }
seconds="${2:-30}"
case "$seconds" in *[!0-9]*) echo "seconds must be a number: $seconds" >&2; exit 1 ;; esac
root="$(dirname "$here")"
build="$here/build"
corpus="$build/corpus/$target"

mkdir -p "$build" "$corpus"
cp -n "$here/seeds/$target/"* "$corpus/" 2>/dev/null || true

includes=()
for dir in "$root"/lib/*/include; do
    includes+=(-I"$dir")
done
clang -g -O1 -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all \
    "${includes[@]}" "$root"/lib/*/src/*.c \
    "$here/fuzz_$target.c" -o "$build/fuzz_$target"

cd "$build"
"./fuzz_$target" -max_total_time="$seconds" -print_final_stats=1 "$corpus"
