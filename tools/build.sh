#!/usr/bin/env bash
# Configures and builds a preset, in the toolchain container for an os, otherwise with the
# toolchain picked by tools/setup.sh:
#   tools/build.sh [os] <preset> [targets...] [-- configure args...]
#   tools/build.sh linux release
#   tools/build.sh debug test -- -DPLAT_APP_CHANNEL=managed
# The container builds in build/toolchain-<os>-<preset>, see tools/toolchain/run.sh for its
# options. Build dirs are configured until a configure succeeds or when given configure args, builds
# reconfigure by themselves when CMake files change.
set -euo pipefail

usage() {
    sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}

tools=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
cd "$tools/.."

(($# >= 1)) || usage
runner=("$tools/exec.sh")
if [[ -f $tools/toolchain/$1.Containerfile ]]; then
    runner=("$tools/toolchain/run.sh" "$1")
    shift
fi
(($# >= 1)) || usage
preset=$1
shift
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

build_args=()
if ((${#targets[@]})); then
    build_args=(-t "${targets[@]}")
fi

# The script gets the arguments as $@ instead of having them pasted into its text
# shellcheck disable=SC2016
exec "${runner[@]}" bash -euo pipefail -c '
    preset=$1 count=$2
    shift 2
    if [[ ! -f build/${BUILD_DIR_PREFIX:-}$preset/build.ninja ]] || ((count)); then
        cmake --preset "$preset" "${@:1:count}"
    fi
    shift "$count"
    cmake --build --preset "$preset" "$@"
' build "$preset" "${#configure_args[@]}" "${configure_args[@]}" "${build_args[@]}"
