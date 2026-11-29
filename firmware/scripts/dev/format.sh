#!/usr/bin/env bash
# Formats the C code with .clang-format, or with --check only reports files that
# are not formatted. Needs exactly the clang-format of requirements-dev.txt (pip
# install -r requirements-dev.txt): other versions lay the code out differently.
set -euo pipefail

cd "$(dirname "$0")/../.."
WANTED="$(sed -n 's/^clang-format==//p' requirements-dev.txt)"

have="$(clang-format --version | grep -o '[0-9]\+\.[0-9]\+\.[0-9]\+' | head -1)"
if [ "$have" != "$WANTED" ]; then
    echo "clang-format $WANTED is needed, this is $have" >&2
    exit 1
fi

# Every C file of ours; what the build generates (src/gen/, *_gen.*) is left alone.
mapfile -t files < <(find src lib test fuzz -name '*.[ch]' \
    -not -path 'src/gen/*' -not -path 'fuzz/build/*' -not -name '*_gen.*' | sort)
if [ "${1:-}" = "--check" ]; then
    clang-format --dry-run -Werror "${files[@]}"
else
    clang-format -i "${files[@]}"
fi
