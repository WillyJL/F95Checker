#!/usr/bin/env bash
# Builds in the toolchain container, so nothing but podman or docker is needed on the host:
#   tools/build.sh <os> <preset> [targets...] [-- configure args...]
#   tools/build.sh linux release
#   tools/build.sh linux debug test -- -DPLAT_APP_CHANNEL=managed
# Builds go in build/<os>-<preset>, compiler caches in build/.ccache. Build dirs are configured when
# new or given configure args, builds reconfigure by themselves when CMake files change.
# CONTAINER_ENGINE picks podman or docker (podman when both exist), TOOLCHAIN_IMAGE the image name.
# The image is pulled when published, built locally otherwise (see tools/toolchain/image.sh).
set -euo pipefail

usage() {
    sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}

(($# >= 2)) || usage
os=$1
preset=$2
shift 2
targets=()
configure_args=()
while (($#)); do
    if [[ $1 == -- ]]; then
        shift
        configure_args=("$@")
        break
    fi
    targets+=("$1")
    shift
done

case $os in
    linux) ;;
    windows | macos)
        echo "$os builds aren't supported yet" >&2
        exit 1
        ;;
    *) usage ;;
esac

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
toolchain=$repo/tools/toolchain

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

if ! "$engine" image inspect "$image" > /dev/null 2>&1; then
    if ! "$engine" pull "$image" 2> /dev/null; then
        echo "$image isn't published, building it" >&2
        "$engine" build -f "$toolchain/$os.Containerfile" -t "$image" "$toolchain"
    fi
fi

# Same path and user as on the host, so build files, git and file owners all match
run_args=(--rm --security-opt label=disable -v "$repo:$repo" -w "$repo")
if [[ $engine == podman ]]; then
    run_args+=(--userns=keep-id)
else
    run_args+=(--user "$(id -u):$(id -g)")
fi
if [[ -t 0 && -t 1 ]]; then
    run_args+=(-it)
fi
run_args+=(
    -e HOME=/tmp
    -e XDG_CACHE_HOME=/tmp/.cache
    -e CCACHE_DIR="$repo/build/.ccache"
    -e CMAKE_C_COMPILER_LAUNCHER=ccache
    -e CMAKE_CXX_COMPILER_LAUNCHER=ccache
)

build_dir=build/$os-$preset
build_args=()
if ((${#targets[@]})); then
    build_args=(-t "${targets[@]}")
fi

# The script gets the arguments as $@ instead of having them pasted into its text
# shellcheck disable=SC2016
"$engine" run "${run_args[@]}" "$image" bash -euo pipefail -c '
    preset=$1 build_dir=$2 count=$3
    shift 3
    if [[ ! -f $build_dir/CMakeCache.txt ]] || ((count)); then
        cmake --preset "$preset" -B "$build_dir" "${@:1:count}"
    fi
    shift "$count"
    cmake --build "$build_dir" --parallel "$(nproc)" "$@"
' build "$preset" "$build_dir" "${#configure_args[@]}" "${configure_args[@]}" "${build_args[@]}"
