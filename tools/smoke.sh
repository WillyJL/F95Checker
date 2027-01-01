#!/usr/bin/env bash
# Tests a Linux package in other distros' containers: tools/smoke.sh <zip> [image...]
# Each container gets what a typical desktop has (the libraries cmake/bundle-linux.cmake leaves
# out, OpenSSL, a font and a software Vulkan driver), then every library in the package must
# resolve, the app must run for 5 seconds offscreen, and the webview must load a page and run its
# JavaScript, with no network needed.
set -euo pipefail

(($# >= 1)) || {
    sed -n '2,6p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}
zip=$(realpath "$1")
shift
images=("$@")
if ((${#images[@]} == 0)); then
    images=(
        docker.io/library/ubuntu:24.04
        docker.io/library/debian:trixie
        registry.fedoraproject.org/fedora:latest
        docker.io/library/archlinux:latest
    )
fi

tools=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
repo=$(cd "$tools/.." && pwd)
engine=$("$tools/toolchain/engine.sh")

# Extracted by the toolchain, it only sees the repo
mkdir -p "$repo/build"
dir=$(mktemp -d "$repo/build/smoke.XXXXXX")
trap 'rm -rf "$dir"' EXIT
cp "$zip" "$dir/package.zip"
"$tools/toolchain/run.sh" linux bash -c 'cd "$1" && cmake -E tar xf package.zip && rm package.zip' \
    extract "$dir"

# shellcheck disable=SC2016
check='
set -eu
. /etc/os-release
case "$ID" in
    ubuntu | debian)
        apt-get update -qq
        DEBIAN_FRONTEND=noninteractive apt-get install -qq -y --no-install-recommends \
            libgl1 libegl1 libgbm1 libdrm2 libvulkan1 mesa-vulkan-drivers libx11-6 libx11-xcb1 \
            libxcb1 libxext6 libxrender1 libxfixes3 libxrandr2 libxi6 libxcursor1 libxcomposite1 \
            libxdamage1 libxtst6 libxshmfence1 libwayland-client0 libwayland-cursor0 \
            libwayland-egl1 libfontconfig1 libfreetype6 libasound2t64 libdbus-1-3 libudev1 \
            libsystemd0 libglib2.0-0t64 zlib1g libssl3t64 fonts-dejavu-core > /dev/null
        ;;
    fedora)
        dnf install -q -y --setopt=install_weak_deps=False \
            mesa-libGL mesa-libEGL mesa-libgbm libdrm vulkan-loader mesa-vulkan-drivers libX11 \
            libX11-xcb libxcb libXext libXrender libXfixes libXrandr libXi libXcursor \
            libXcomposite libXdamage libXtst libxshmfence libwayland-client libwayland-cursor \
            libwayland-egl fontconfig freetype alsa-lib dbus-libs systemd-libs glib2 openssl-libs \
            dejavu-sans-fonts findutils > /dev/null
        ;;
    arch)
        pacman -Syu --noconfirm --needed --quiet \
            mesa vulkan-icd-loader vulkan-swrast libx11 libxcb libxext libxrender libxfixes \
            libxrandr libxi libxcursor libxcomposite libxdamage libxtst libxshmfence wayland \
            fontconfig freetype2 alsa-lib dbus systemd-libs glib2 zlib openssl ttf-dejavu \
            > /dev/null
        ;;
    *)
        echo "Unknown distro $ID" >&2
        exit 1
        ;;
esac

missing=$(find /pkg -type f \( -name "*.so*" -o -perm -u+x \) -exec ldd {} + 2> /dev/null \
    | grep "not found" | sort -u || true)
if [ -n "$missing" ]; then
    echo "Missing libraries:" >&2
    echo "$missing" >&2
    exit 1
fi

export HOME=$(mktemp -d)
code=0
SDL_VIDEO_DRIVER=offscreen timeout 5 /pkg/F95Checker > /tmp/app.log 2>&1 || code=$?
if [ "$code" != 124 ]; then
    echo "The app exited with $code:" >&2
    cat /tmp/app.log >&2
    exit 1
fi

page="data:text/html,<a href=https://example.invalid/>link</a>"
mkfifo /tmp/in
QT_QPA_PLATFORM=offscreen timeout 60 /pkg/webview/F95Checker-webview < /tmp/in > /tmp/out \
    2> /tmp/err &
exec 3> /tmp/in
config="{\"action\":\"redirect\",\"url\":\"$page\",\"css\":\"a\",\"private\":true"
echo "$config,\"software\":true}" >&3
for _ in $(seq 60); do
    grep -q "\"redirect\"" /tmp/out && break
    sleep 1
done
exec 3>&-
wait || true
if ! grep -q "example.invalid" /tmp/out; then
    echo "The webview did not follow the link:" >&2
    cat /tmp/out /tmp/err >&2
    exit 1
fi
echo "$PRETTY_NAME: OK"
'

failed=0
for image in "${images[@]}"; do
    echo "Testing in $image" >&2
    if ! "$engine" run --rm --security-opt label=disable -v "$dir:/pkg:ro" "$image" sh -c "$check"
    then
        echo "$image: FAILED" >&2
        failed=1
    fi
done
exit "$failed"
