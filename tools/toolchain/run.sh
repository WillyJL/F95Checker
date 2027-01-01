#!/usr/bin/env bash
# Runs a command in the toolchain container: tools/toolchain/run.sh <os> <command> [args...]
# The repo is mounted at the same path with the same user, so build files, git and file owners all
# match the host. Presets build in build/toolchain-<os>-<preset> there, compiler caches go in
# build/.ccache.
# CONTAINER_ENGINE picks podman or docker (podman when both exist), TOOLCHAIN_IMAGE the image name.
# The image is pulled when published, built locally otherwise (see image.sh).
set -euo pipefail

(($# >= 2)) || {
    sed -n '2,7p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}
os=$1
shift

toolchain=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
repo=$(cd "$toolchain/../.." && pwd)

engine=$("$toolchain/engine.sh")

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
    # Podman adds the user to /etc/passwd, docker doesn't and getpwuid() fails without it (D-Bus
    # rejects the connection, home dir lookups come back empty)
    uid=$(id -u)
    gid=$(id -g)
    users="$repo/build/.toolchain-users"
    mkdir -p "$users"
    tmp=$(mktemp "$users/.tmp.XXXXXX")
    printf 'root:x:0:0:root:/root:/bin/sh\nuser:x:%s:%s:container user:/tmp:/bin/sh\n' \
        "$uid" "$gid" > "$tmp"
    mv -f "$tmp" "$users/passwd"
    tmp=$(mktemp "$users/.tmp.XXXXXX")
    printf 'root:x:0:\nuser:x:%s:\n' "$gid" > "$tmp"
    mv -f "$tmp" "$users/group"
    run_args+=(
        --user "$uid:$gid"
        -v "$users/passwd:/etc/passwd:ro"
        -v "$users/group:/etc/group:ro"
    )
fi
if [[ -t 0 && -t 1 ]]; then
    run_args+=(-t)
fi
run_args+=(
    -e HOME=/tmp
    -e XDG_CACHE_HOME=/tmp/.cache
    -e BUILD_DIR_PREFIX="toolchain-$os-"
    -e CCACHE_DIR="$repo/build/.ccache"
    -e CMAKE_C_COMPILER_LAUNCHER=ccache
    -e CMAKE_CXX_COMPILER_LAUNCHER=ccache
)

exec "$engine" run "${run_args[@]}" "$image" "$@"
