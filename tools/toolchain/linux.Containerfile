# Linux build toolchain, used by tools/build.sh and CI
# Ubuntu 22.04 sets the glibc floor (2.35), Qt's own Linux binaries need 2.34 since Qt 6.10
FROM docker.io/library/ubuntu:22.04

ARG LLVM_VERSION=23
ARG QT_VERSION=6.12.1
ARG CMAKE_VERSION=4.5.2
ARG MESON_VERSION=1.13.1
# aqtinstall from git, 3.3.0 can't install Qt WebEngine since it moved to the extensions repository
ARG AQT_COMMIT=4c759852b1108cc801d8e24979136b895b5155d4

ENV DEBIAN_FRONTEND=noninteractive

# Build tools, SDL's video headers (it loads the libraries at runtime), what Qt's CMake config
# looks for, and what Qt WebEngine, lavapipe and dbus-daemon need to run the tests offscreen
RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates curl gnupg git file ccache nasm ninja-build pkg-config patchelf \
        python3 python3-venv python3-pip \
        libstdc++-12-dev libgcc-12-dev \
        libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev \
        libxtst-dev libxkbcommon-dev libdrm-dev libgbm-dev libgl-dev libgles-dev libegl-dev \
        libdbus-1-dev libibus-1.0-dev libudev-dev libwayland-dev libdecor-0-dev \
        libfontconfig1 libfreetype6 libglib2.0-0 libnss3 libxcomposite1 libxdamage1 libxkbfile1 \
        libxshmfence1 libasound2 libcups2 libxkbcommon-x11-0 libxcb-cursor0 libxcb-icccm4 \
        libxcb-image0 libxcb-keysyms1 libxcb-randr0 libxcb-render-util0 libxcb-shape0 \
        libxcb-xinerama0 libxcb-xkb1 libxcb-xinput0 libopengl0 \
        libvulkan1 mesa-vulkan-drivers dbus \
    && rm -rf /var/lib/apt/lists/*

# Same clang as developers use, so formatting and warnings match, clangd for editors
RUN curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key | gpg --dearmor -o /usr/share/keyrings/llvm.gpg \
    && echo "deb [signed-by=/usr/share/keyrings/llvm.gpg] http://apt.llvm.org/jammy/ llvm-toolchain-jammy-${LLVM_VERSION} main" \
        > /etc/apt/sources.list.d/llvm.list \
    && apt-get update && apt-get install -y --no-install-recommends \
        clang-${LLVM_VERSION} lld-${LLVM_VERSION} llvm-${LLVM_VERSION} clang-format-${LLVM_VERSION} \
        clangd-${LLVM_VERSION} \
        libclang-rt-${LLVM_VERSION}-dev \
    && rm -rf /var/lib/apt/lists/* \
    && for tool in clang clang++ clang-format clangd ld.lld lld llvm-ar llvm-ranlib llvm-nm llvm-symbolizer; do \
        ln -s "/usr/bin/${tool}-${LLVM_VERSION}" "/usr/local/bin/${tool}"; \
    done

# Newer CMake and meson than Ubuntu has, in their own venv so CMake still finds the system Python
RUN python3 -m venv /opt/tools \
    && /opt/tools/bin/pip install --no-cache-dir \
        "cmake==${CMAKE_VERSION}" "meson==${MESON_VERSION}" "aqtinstall @ git+https://github.com/miurahr/aqtinstall@${AQT_COMMIT}" \
    && for tool in cmake ctest meson aqt; do ln -s "/opt/tools/bin/${tool}" "/usr/local/bin/${tool}"; done

# Qt's open source binaries (LGPLv3), sources at https://download.qt.io/official_releases/qt/
RUN aqt install-qt linux desktop "${QT_VERSION}" linux_gcc_64 -m qtwebengine qtwebchannel qtpositioning -O /opt/qt \
    && rm -f aqtinstall.log
ENV CMAKE_PREFIX_PATH=/opt/qt/${QT_VERSION}/gcc_64
# Packages built here bundle what the webview needs beyond a typical desktop (cmake/package.cmake)
ENV BUNDLE_RUNTIME=ON

LABEL org.opencontainers.image.source="https://github.com/WillyJL/F95Checker"
LABEL org.opencontainers.image.description="Linux build toolchain: clang ${LLVM_VERSION}, Qt ${QT_VERSION} (LGPLv3, sources at https://download.qt.io/official_releases/qt/)"
