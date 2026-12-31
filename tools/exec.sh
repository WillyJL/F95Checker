#!/usr/bin/env bash
# Runs a command with the toolchain picked by tools/setup.sh, on the host or in the toolchain
# container, so editors and their tasks work the same both ways: tools/exec.sh <command> [args...]
# TOOLCHAIN_CONTAINER=<os> overrides the choice, set but empty for the host.
set -euo pipefail

tools=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
container=
if [[ -v TOOLCHAIN_CONTAINER ]]; then
    container=$TOOLCHAIN_CONTAINER
elif [[ -f $tools/.toolchain ]]; then
    container=$(< "$tools/.toolchain")
fi

if [[ -n $container ]]; then
    exec "$tools/toolchain/run.sh" "$container" "$@"
fi
exec "$@"
