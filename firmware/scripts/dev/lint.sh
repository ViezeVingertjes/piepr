#!/usr/bin/env bash
# Looks for mistakes the builds don't catch: strict compiler warnings for the
# libraries in lib/, ruff for the Python scripts, shellcheck for the shell
# scripts. Says what it found and fails when there is anything.
# Needs gcc, and ruff and shellcheck from requirements-dev.txt.
set -uo pipefail

cd "$(dirname "$0")/../../.." || exit 1
failed=0

includes=()
for dir in firmware/lib/*/include; do
    includes+=(-I"$dir")
done
gcc -std=c11 -fsyntax-only -Werror -Wall -Wextra -Wshadow -Wconversion -Wsign-conversion \
    -Wformat=2 -Wformat-signedness -Wcast-qual -Wstrict-prototypes -Wmissing-prototypes -Wundef \
    "${includes[@]}" firmware/lib/*/src/*.c || failed=1

ruff check --quiet firmware/scripts tools || failed=1

mapfile -t scripts < <(git ls-files '*.sh')
shellcheck "${scripts[@]}" || failed=1

exit $failed
