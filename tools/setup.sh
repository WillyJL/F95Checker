#!/usr/bin/env bash
# Picks the toolchain tools/exec.sh runs commands with, saved in tools/.toolchain:
#   tools/setup.sh linux  # the toolchain container, pulled or built now
#   tools/setup.sh host   # the compilers installed on this machine
set -euo pipefail

(($# == 1)) || {
    sed -n '2,4p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}
tools=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)

if [[ $1 == host ]]; then
    rm -f "$tools/.toolchain"
    build_dir=build/\<preset\>
else
    "$tools/toolchain/run.sh" "$1" true
    echo "$1" > "$tools/.toolchain"
    build_dir=build/$1-\<preset\>
fi

# Build dirs differ per toolchain, and .clangd and build/current follow the last configured one
echo "Using the $1 toolchain, builds go in $build_dir. Configure with:"
echo "  tools/exec.sh cmake --preset debug"
