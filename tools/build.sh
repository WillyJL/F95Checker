#!/usr/bin/env bash
# Configures and builds a preset in the toolchain container, so nothing but podman or docker is
# needed on the host:
#   tools/build.sh <os> <preset> [targets...] [-- configure args...]
#   tools/build.sh linux release
#   tools/build.sh linux debug test -- -DPLAT_APP_CHANNEL=managed
# Builds go in build/<os>-<preset>, see tools/toolchain/run.sh for the options. Build dirs are
# configured when new or given configure args, builds reconfigure by themselves when CMake files
# change.
set -euo pipefail

(($# >= 2)) || {
    sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}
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

build_args=()
if ((${#targets[@]})); then
    build_args=(-t "${targets[@]}")
fi

# The script gets the arguments as $@ instead of having them pasted into its text
# shellcheck disable=SC2016
exec "$(dirname "${BASH_SOURCE[0]}")/toolchain/run.sh" "$os" bash -euo pipefail -c '
    preset=$1 count=$2
    shift 2
    if [[ ! -f build/$BUILD_DIR_PREFIX$preset/CMakeCache.txt ]] || ((count)); then
        cmake --preset "$preset" "${@:1:count}"
    fi
    shift "$count"
    cmake --build --preset "$preset" "$@"
' build "$preset" "${#configure_args[@]}" "${configure_args[@]}" "${build_args[@]}"
