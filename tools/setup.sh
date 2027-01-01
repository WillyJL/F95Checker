#!/usr/bin/env bash
# Picks the toolchain tools/exec.sh runs commands with, saved in tools/.toolchain:
#   tools/setup.sh linux  # the toolchain container, pulled or built now, older images removed
#   tools/setup.sh host   # the compilers installed on this machine
set -euo pipefail

(($# == 1)) || {
    sed -n '2,4p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}
os=$1
tools=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)

if [[ $os == host ]]; then
    rm -f "$tools/.toolchain"
    build_dir=build/\<preset\>
else
    "$tools/toolchain/run.sh" "$os" true
    echo "$os" > "$tools/.toolchain"
    build_dir=build/toolchain-$os-\<preset\>

    # Only tags of this os from this image name, other images and layers are left alone
    engine=$("$tools/toolchain/engine.sh")
    image=$("$tools/toolchain/image.sh" "$os")
    name=${image%:*}
    "$engine" images --format '{{.Repository}}:{{.Tag}}' "$name" | while read -r old; do
        if [[ $old == "$name:$os-"* && $old != "$image" ]]; then
            echo "Removing $old"
            "$engine" rmi "$old" > /dev/null || echo "Couldn't remove $old, keeping it" >&2
        fi
    done
fi

# Build dirs differ per toolchain, and .clangd and build/current follow the last configured one
echo "Using the $os toolchain, builds go in $build_dir:"
echo "  tools/build.sh debug"
