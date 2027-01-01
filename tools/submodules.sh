#!/usr/bin/env bash
# Checks out the submodules the build needs, not the ones they bring along for their own builds
# (like SDL_image's vendored libraries): tools/submodules.sh [git submodule update args...]
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
git submodule update --init "$@"
git -C lib/plat submodule update --init "$@"
