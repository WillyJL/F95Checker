#!/usr/bin/env bash
# Prints the toolchain image for an OS: tools/toolchain/image.sh <os>
# Tagged by a hash of <os>.Containerfile and the files in <os>/ it can copy in, so an unchanged
# toolchain is pulled and a changed one is built. TOOLCHAIN_IMAGE overrides the image name.
set -euo pipefail

(($# == 1)) || {
    sed -n '2,4p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}
os=$1
toolchain=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
[[ -f $toolchain/$os.Containerfile ]] || {
    echo "No toolchain for $os" >&2
    exit 1
}

hash=$(
    cd "$toolchain"
    {
        sha256sum "$os.Containerfile"
        if [[ -d $os ]]; then
            find "$os" -type f -print0 | sort -z | xargs -0 sha256sum
        fi
    } | sha256sum | cut -c1-16
)
echo "${TOOLCHAIN_IMAGE:-ghcr.io/willyjl/f95checker-toolchain}:$os-$hash"
