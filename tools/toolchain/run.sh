#!/usr/bin/env bash
# Runs a command in the toolchain container: tools/toolchain/run.sh <os> <command> [args...]
# The repo is mounted at the same path with the same user, so build files, git and file owners all
# match the host. Presets build in build/<os>-<preset> there, compiler caches go in build/.ccache.
# CONTAINER_ENGINE picks podman or docker (podman when both exist), TOOLCHAIN_IMAGE the image name.
# The image is pulled when published, built locally otherwise (see image.sh).
set -euo pipefail

(($# >= 2)) || {
    sed -n '2,6p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}
os=$1
shift

toolchain=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
repo=$(cd "$toolchain/../.." && pwd)

engine=${CONTAINER_ENGINE:-}
if [[ -z $engine ]]; then
    if command -v podman > /dev/null; then
        engine=podman
    elif command -v docker > /dev/null; then
        engine=docker
    else
        echo "Install podman or docker" >&2
        exit 1
    fi
fi

image=$("$toolchain/image.sh" "$os")

# Progress goes to stderr, stdout can be a language server's protocol stream
if ! "$engine" image inspect "$image" > /dev/null 2>&1; then
    if ! "$engine" pull "$image" >&2; then
        echo "$image isn't published, building it" >&2
        "$engine" build -f "$toolchain/$os.Containerfile" -t "$image" "$toolchain" >&2
    fi
fi

workdir=$repo
if [[ $PWD == "$repo" || $PWD == "$repo"/* ]]; then
    workdir=$PWD
fi

# --init so the command gets signals even though it's process 1, -i for stdin (clangd)
run_args=(--rm --init -i --security-opt label=disable -v "$repo:$repo" -w "$workdir")
if [[ $engine == podman ]]; then
    run_args+=(--userns=keep-id)
else
    run_args+=(--user "$(id -u):$(id -g)")
fi
if [[ -t 0 && -t 1 ]]; then
    run_args+=(-t)
fi
run_args+=(
    -e HOME=/tmp
    -e XDG_CACHE_HOME=/tmp/.cache
    -e BUILD_DIR_PREFIX="$os-"
    -e CCACHE_DIR="$repo/build/.ccache"
    -e CMAKE_C_COMPILER_LAUNCHER=ccache
    -e CMAKE_CXX_COMPILER_LAUNCHER=ccache
)

exec "$engine" run "${run_args[@]}" "$image" "$@"
