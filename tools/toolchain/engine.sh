#!/usr/bin/env bash
# Prints the container engine to use: CONTAINER_ENGINE, otherwise podman, otherwise docker
set -euo pipefail

if [[ -n ${CONTAINER_ENGINE:-} ]]; then
    echo "$CONTAINER_ENGINE"
elif command -v podman > /dev/null; then
    echo podman
elif command -v docker > /dev/null; then
    echo docker
else
    echo "Install podman or docker" >&2
    exit 1
fi
