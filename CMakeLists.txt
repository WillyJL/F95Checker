cmake_minimum_required(VERSION 3.22)
find_package(Python)

project(
    F95Checker
    VERSION 12.0.0
    SPDX_LICENSE GPL-3.0
    LANGUAGES C CXX
)

# Global compiler options
set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
include_directories(
    # Source code
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/lib"
    # Generated code
    "${CMAKE_CURRENT_BINARY_DIR}/lib"
)
# Only for C and C++, NASM doesn't take them
add_compile_options(
    # Show colors through Ninja pipes
    "$<$<COMPILE_LANGUAGE:C,CXX>:-fdiagnostics-color=always>"
    # Stop on first error
    "$<$<COMPILE_LANGUAGE:C,CXX>:-Wfatal-errors>"
    # Relative path for __FILE__
    "$<$<COMPILE_LANGUAGE:C,CXX>:-fmacro-prefix-map=${CMAKE_SOURCE_DIR}=.>"
)

# Everything but main() goes in a library, so tests can link against it too
set(CORE ${PROJECT_NAME}-core)
file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
set(core_sources "${sources}")
list(FILTER core_sources EXCLUDE REGEX "/src/main\\.c$")
add_library(${CORE} STATIC "${core_sources}")

# Main executable
add_executable(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/src/main.c")
target_link_libraries(${PROJECT_NAME} ${CORE})

# Tests, each file is a suite and runs as its own ctest test
set(TESTS ${PROJECT_NAME}-tests)
file(GLOB test_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.c" "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.h")
add_executable(${TESTS} EXCLUDE_FROM_ALL "${test_sources}")
target_link_libraries(${TESTS} ${CORE})
target_compile_definitions(${TESTS} PRIVATE TEST_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts")
# Sample of each format and animated ones
target_compile_definitions(${TESTS} PRIVATE TEST_IMAGES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/lib/sdl3_image/test")
add_subdirectory(tests)
add_custom_target(test
    COMMAND "${CMAKE_CTEST_COMMAND}" --output-on-failure
    DEPENDS ${TESTS} plat-tests
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tests"
    USES_TERMINAL
)

foreach(target ${CORE} ${PROJECT_NAME} ${TESTS})
    target_compile_options(${target} PRIVATE "-Wall" "-Wextra" "-Werror")
    target_compile_options(${target} PRIVATE "-Wno-error=unused-function" "-Wno-error=unused-label" "-Wno-error=unused-parameter" "-Wno-error=unused-variable" "-Wno-error=unused-but-set-variable")
    target_compile_options(${target} PRIVATE "-flto=auto")
endforeach()
foreach(target ${PROJECT_NAME} ${TESTS})
    target_link_options(${target} PRIVATE "-fuse-ld=lld")
    target_link_libraries(${target} "-static-libgcc" "-static-libstdc++")
endforeach()

# Clangd
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/.clangd.in ${CMAKE_CURRENT_SOURCE_DIR}/.clangd @ONLY)

# Current build symlink
add_custom_target(
    build-current
    COMMAND "${CMAKE_COMMAND}" -E create_symlink "${CMAKE_BINARY_DIR}" "${CMAKE_SOURCE_DIR}/build/current"
)
add_dependencies(${PROJECT_NAME} build-current)

# Python (needed for codegen)
execute_process(
    COMMAND "${Python_EXECUTABLE}" -m venv "${CMAKE_CURRENT_BINARY_DIR}/venv"
    COMMAND_ERROR_IS_FATAL ANY
)
set(Python_EXECUTABLE "${CMAKE_CURRENT_BINARY_DIR}/venv/bin/python")

# plat
add_subdirectory(lib/plat EXCLUDE_FROM_ALL)
# dev and managed (distro packages) builds never update themselves, CI sets beta or release
set(PLAT_APP_CHANNEL "dev" CACHE STRING "Release channel of the build")
set_property(CACHE PLAT_APP_CHANNEL PROPERTY STRINGS dev managed beta release)
if(NOT PLAT_APP_CHANNEL MATCHES "^(dev|managed|beta|release)$")
    message(FATAL_ERROR "PLAT_APP_CHANNEL must be dev, managed, beta or release, not \"${PLAT_APP_CHANNEL}\"")
endif()
# CI uses git rev-list --count HEAD, which orders betas and releases built from dev
set(PLAT_APP_BUILD "0" CACHE STRING "Build number")
if(NOT PLAT_APP_BUILD MATCHES "^(0|[1-9][0-9]*)$")
    message(FATAL_ERROR "PLAT_APP_BUILD must be a number, not \"${PLAT_APP_BUILD}\"")
endif()
if(PLAT_APP_CHANNEL MATCHES "^(beta|release)$" AND PLAT_APP_BUILD EQUAL 0)
    message(FATAL_ERROR "PLAT_APP_BUILD is needed for ${PLAT_APP_CHANNEL} builds")
endif()
target_compile_definitions(
    plat
    PUBLIC
        PLAT_APP_NAME="${PROJECT_NAME}"
        PLAT_APP_VERSION="${CMAKE_PROJECT_VERSION}"
        PLAT_APP_CHANNEL="${PLAT_APP_CHANNEL}"
        PLAT_APP_BUILD=${PLAT_APP_BUILD}
)
target_link_libraries(${CORE} plat)

# argtable3
# Its cmake_minimum_required is too old for option() to respect normal variables by default
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
set(ARGTABLE3_ENABLE_EXAMPLES OFF)
set(ARGTABLE3_ENABLE_TESTS OFF)
add_subdirectory(lib/argtable3 EXCLUDE_FROM_ALL)
unset(CMAKE_POLICY_DEFAULT_CMP0077)
# C23 strchr() returns const for const input, which its getopt code doesn't expect
set_target_properties(argtable3 PROPERTIES C_STANDARD 11)
target_link_libraries(${CORE} argtable3)

# c7zip (7zip wrapped to C)
add_subdirectory(lib/c7zip EXCLUDE_FROM_ALL)
target_link_libraries(c7zip plat)
target_link_libraries(${CORE} c7zip)
# Formats register themselves from objects nothing references, which the linker would leave out of
# the core library, so executables get all of them directly
target_link_libraries(${CORE} "$<TARGET_OBJECTS:c7zip>")

# wolfSSL (before cURL, which links to it)
set(WOLFSSL_CRYPT_TESTS OFF)
set(WOLFSSL_CURL ON)
set(WOLFSSL_EXAMPLES OFF)
add_subdirectory(lib/wolfssl EXCLUDE_FROM_ALL)
target_link_libraries(${CORE} wolfssl)

# cURL
set(BUILD_CURL_EXE OFF)
set(BUILD_LIBCURL_DOCS OFF)
set(BUILD_MISC_DOCS OFF)
set(BUILD_STATIC_CURL ON)
set(CURL_BROTLI "OFF" CACHE STRING "NO BROTLI")
set(CURL_DISABLE_INSTALL ON)
set(CURL_USE_LIBPSL OFF)
set(CURL_USE_LIBSSH2 OFF)
set(CURL_USE_OPENSSL OFF)
set(CURL_USE_WOLFSSL ON)
set(CURL_ZLIB "OFF" CACHE STRING "NO ZLIB")
set(CURL_ZSTD "OFF" CACHE STRING "NO ZSTD")
set(ENABLE_CURL_MANUAL OFF)
set(PERL_EXECUTABLE OFF)
set(USE_LIBIDN2 OFF)
set(USE_NGHTTP2 OFF)
# Only HTTP(S) is needed, there is no single option to disable all other protocols
set(CURL_DISABLE_DICT ON)
set(CURL_DISABLE_FILE ON)
set(CURL_DISABLE_FTP ON)
set(CURL_DISABLE_GOPHER ON)
set(CURL_DISABLE_IMAP ON)
set(CURL_DISABLE_IPFS ON)
set(CURL_DISABLE_LDAP ON)
set(CURL_DISABLE_LDAPS ON)
set(CURL_DISABLE_MQTT ON)
set(CURL_DISABLE_POP3 ON)
set(CURL_DISABLE_RTSP ON)
set(CURL_DISABLE_SMTP ON)
set(CURL_DISABLE_TELNET ON)
set(CURL_DISABLE_TFTP ON)
set(CURL_DISABLE_WEBSOCKETS ON)
# Use the bundled wolfSSL target, otherwise it looks for one installed on the system
set(WOLFSSL_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/lib/wolfssl")
set(WOLFSSL_LIBRARY wolfssl)
# Its checks for these try to link wolfSSL, which isn't built yet at configure time
set(HAVE_WC_DES_ECBENCRYPT ON)
set(HAVE_WOLFSSL_BIO_NEW ON)
set(HAVE_WOLFSSL_BIO_SET_SHUTDOWN OFF) # Needs WOLFSSL_OPENSSLALL
set(HAVE_WOLFSSL_GET_PEER_CERTIFICATE ON)
set(HAVE_WOLFSSL_USEALPN ON)
add_subdirectory(lib/curl EXCLUDE_FROM_ALL)
target_compile_options(libcurl_static PRIVATE "-Wno-reserved-identifier")
target_link_libraries(${CORE} libcurl_static)

# Vendored libraries resolve find_package() of other vendored libraries through lib/cmake
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/lib/cmake")

# zlib (for libpng)
set(ZLIB_BUILD_SHARED OFF)
set(ZLIB_BUILD_TESTING OFF)
set(ZLIB_INSTALL OFF)
add_subdirectory(lib/zlib EXCLUDE_FROM_ALL)

# libpng (for FreeType, color emoji fonts store glyphs as PNG)
set(PNG_FRAMEWORK OFF)
set(PNG_SHARED OFF)
set(PNG_STATIC ON)
set(PNG_TESTS OFF)
set(PNG_TOOLS OFF)
set(SKIP_INSTALL_ALL ON)
add_subdirectory(lib/libpng EXCLUDE_FROM_ALL)

# FreeType (for dcimgui)
set(FT_DISABLE_BROTLI ON)
set(FT_DISABLE_BZIP2 ON)
set(FT_DISABLE_HARFBUZZ ON)
set(FT_REQUIRE_PNG ON)
set(FT_REQUIRE_ZLIB ON)
add_subdirectory(lib/freetype EXCLUDE_FROM_ALL)
unset(SKIP_INSTALL_ALL)

# dcimgui (ImGui via dear_bindings)
add_subdirectory(lib/dcimgui EXCLUDE_FROM_ALL)
target_link_libraries(dcimgui freetype plat SDL3-static)
target_link_libraries(${CORE} dcimgui)

# Fonts (generate embedded C sources)
add_subdirectory(lib/fonts EXCLUDE_FROM_ALL)
target_link_libraries(${CORE} fonts)

# Icons (generate embedded C sources)
add_subdirectory(lib/icons EXCLUDE_FROM_ALL)
target_link_libraries(${CORE} icons)

# json-c
add_subdirectory(lib/json-c EXCLUDE_FROM_ALL)
target_link_libraries(${CORE} json-c)

# lexbor
set(LEXBOR_BUILD_SHARED OFF)
set(LEXBOR_INSTALL_HEADERS OFF)
add_subdirectory(lib/lexbor EXCLUDE_FROM_ALL)
target_link_libraries(${CORE} lexbor_static)

# SDL3
set(SDL_AUDIO OFF)
set(SDL_CAMERA OFF)
set(SDL_DIALOG OFF)
set(SDL_GPU ON)
set(SDL_HAPTIC OFF)
set(SDL_INSTALL OFF)
set(SDL_POWER OFF)
set(SDL_RENDER OFF)
set(SDL_SENSOR OFF)
set(SDL_STATIC ON)
set(SDL_TEST_LIBRARY OFF)
set(SDL_TESTS OFF)
set(SDL_UNINSTALL OFF)
add_subdirectory(lib/sdl3 EXCLUDE_FROM_ALL)
target_compile_options(SDL3-static PRIVATE "-Wno-unused-but-set-global")
target_link_libraries(${CORE} SDL3-static)

# libwebp (for SDL_image)
set(WEBP_BUILD_ANIM_UTILS OFF)
set(WEBP_BUILD_CWEBP OFF)
set(WEBP_BUILD_DWEBP OFF)
set(WEBP_BUILD_EXTRAS OFF)
set(WEBP_BUILD_GIF2WEBP OFF)
set(WEBP_BUILD_IMG2WEBP OFF)
set(WEBP_BUILD_VWEBP OFF)
set(WEBP_BUILD_WEBPINFO OFF)
set(WEBP_BUILD_WEBPMUX OFF)
add_subdirectory(lib/libwebp EXCLUDE_FROM_ALL)

# dav1d (for libavif), it only builds with meson
find_program(MESON_EXECUTABLE meson REQUIRED)
find_program(NINJA_EXECUTABLE ninja REQUIRED)
set(dav1d_source_dir "${CMAKE_CURRENT_SOURCE_DIR}/lib/dav1d")
set(dav1d_binary_dir "${CMAKE_CURRENT_BINARY_DIR}/lib/dav1d")
set(dav1d_library "${dav1d_binary_dir}/src/${CMAKE_STATIC_LIBRARY_PREFIX}dav1d${CMAKE_STATIC_LIBRARY_SUFFIX}")
include(ExternalProject)
ExternalProject_Add(dav1d_meson
    SOURCE_DIR "${dav1d_source_dir}"
    BINARY_DIR "${dav1d_binary_dir}"
    # Always optimized, decoding is slow otherwise
    CONFIGURE_COMMAND ${CMAKE_COMMAND} -E env "CC=${CMAKE_C_COMPILER}"
        ${MESON_EXECUTABLE} setup --buildtype=release --default-library=static
        -Denable_tools=false -Denable_examples=false -Denable_tests=false -Denable_docs=false
        -Dlogging=false
        "${dav1d_binary_dir}" "${dav1d_source_dir}"
    BUILD_COMMAND ${NINJA_EXECUTABLE} -C "${dav1d_binary_dir}"
    INSTALL_COMMAND ""
    BUILD_BYPRODUCTS "${dav1d_library}"
    USES_TERMINAL_CONFIGURE ON
    USES_TERMINAL_BUILD ON
)
# The generated version header is in the build dir, which must exist for the include path
file(MAKE_DIRECTORY "${dav1d_binary_dir}/include")
find_package(Threads REQUIRED)
add_library(dav1d INTERFACE)
add_dependencies(dav1d dav1d_meson)
target_link_libraries(dav1d INTERFACE "${dav1d_library}" Threads::Threads ${CMAKE_DL_LIBS})
target_include_directories(dav1d INTERFACE "${dav1d_source_dir}/include" "${dav1d_binary_dir}/include")
add_library(dav1d::dav1d ALIAS dav1d)

# libyuv (for libavif), its SIMD YUV to RGB conversion makes AVIF decoding up to 2x faster
set(CMAKE_DISABLE_FIND_PACKAGE_JPEG ON)
add_subdirectory(lib/libyuv EXCLUDE_FROM_ALL)
unset(CMAKE_DISABLE_FIND_PACKAGE_JPEG)
target_include_directories(yuv INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/lib/libyuv/include")
add_library(yuv::yuv ALIAS yuv)
# libavif only reads the version when it finds libyuv itself
file(STRINGS "lib/libyuv/include/libyuv/version.h" LIBYUV_VERSION REGEX "#define LIBYUV_VERSION ")
string(REGEX REPLACE ".* ([0-9]+).*" "\\1" LIBYUV_VERSION "${LIBYUV_VERSION}")

# SVT-AV1 (for libavif), encodes animations to AVIF
block()
    # Always optimized, encoding is far too slow otherwise
    set(CMAKE_C_FLAGS_DEBUG "-O2 -g")
    set(CMAKE_CXX_FLAGS_DEBUG "-O2 -g")
    # Also quiets its flags logging, which it only does for debug builds
    set(CMAKE_BUILD_TYPE Release)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_APPS OFF)
    set(BUILD_TESTING OFF)
    set(NATIVE OFF)
    set(SVT_AV1_LTO OFF)
    set(LOG_QUIET ON)
    set(EXCLUDE_HASH ON)
    add_subdirectory(lib/svt-av1 EXCLUDE_FROM_ALL)
endblock()
# libavif includes its headers as svt-av1/*.h like they're installed
file(GLOB svt_headers "${CMAKE_CURRENT_SOURCE_DIR}/lib/svt-av1/Source/API/*.h")
file(COPY ${svt_headers} DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/lib/svt-av1/include/svt-av1")
target_include_directories(SvtAv1Enc INTERFACE "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/lib/svt-av1/include>")

# libavif (for SDL_image, and encoding animations)
set(AVIF_CODEC_AOM OFF)
set(AVIF_CODEC_SVT SYSTEM)
set(AVIF_CODEC_DAV1D SYSTEM)
set(AVIF_JPEG OFF)
set(AVIF_LIBSHARPYUV OFF)
set(AVIF_LIBXML2 OFF)
set(AVIF_LIBYUV SYSTEM)
set(AVIF_ZLIBPNG OFF)
set(BUILD_SHARED_LIBS OFF)
add_subdirectory(lib/libavif EXCLUDE_FROM_ALL)
unset(BUILD_SHARED_LIBS)

# SDL_image
set(SDLIMAGE_DEPS_SHARED OFF)
set(SDLIMAGE_INSTALL OFF)
set(SDLIMAGE_SAMPLES OFF)
set(SDLIMAGE_TESTS OFF)
set(SDLIMAGE_VENDORED OFF)
set(SDLIMAGE_BACKEND_STB ON)
set(SDLIMAGE_AVIF ON)
set(SDLIMAGE_GIF ON)
set(SDLIMAGE_JPG ON)
set(SDLIMAGE_PNG ON)
set(SDLIMAGE_PNG_LIBPNG ON)
set(SDLIMAGE_WEBP ON)
foreach(format ANI BMP JXL LBM PCX PNM QOI SVG TGA TIF XCF XPM XV)
    set(SDLIMAGE_${format} OFF)
endforeach()
foreach(format ANI AVIF BMP GIF JPG TGA WEBP)
    set(SDLIMAGE_${format}_SAVE OFF)
endforeach()
# For the icon of desktop notifications
set(SDLIMAGE_PNG_SAVE ON)
set(BUILD_SHARED_LIBS OFF)
add_subdirectory(lib/sdl3_image EXCLUDE_FROM_ALL)
unset(BUILD_SHARED_LIBS)
# Save support is mostly disabled, leaving its helpers unused
target_compile_options(SDL3_image-static PRIVATE "-Wno-unused-function")
target_link_libraries(${CORE} SDL3_image::SDL3_image-static)
# Directly too, for encoding animations
target_link_libraries(${CORE} avif)

# Basis Universal (C++ wrapped to C), for the compressed texture caches
add_subdirectory(lib/basis EXCLUDE_FROM_ALL)
target_link_libraries(${CORE} basis)

# shlex (port from Python to C++ and wrapped to C)
add_subdirectory(lib/shlex EXCLUDE_FROM_ALL)
target_link_libraries(shlex plat)
target_link_libraries(${CORE} shlex)

# SQLite3
add_subdirectory(lib/sqlite3 EXCLUDE_FROM_ALL)
target_link_libraries(${CORE} sqlite3)

# Integrated browser, its own executable next to the main one (see src/webview/qt/webview.cpp).
# Optional, the rest of the app works without it.
find_package(Qt6 QUIET COMPONENTS Widgets Network WebEngineWidgets WebChannel)
set(webview_sources "${CMAKE_CURRENT_SOURCE_DIR}/src/webview/qt/webview.cpp")
if(Qt6_FOUND)
    set(WEBVIEW ${PROJECT_NAME}-webview)
    add_executable(${WEBVIEW} ${webview_sources})
    set_target_properties(${WEBVIEW} PROPERTIES AUTOMOC ON CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
    # Where the app looks for it (app_webview_exe()), like in the package
    set_target_properties(${WEBVIEW} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/webview")
    target_compile_options(${WEBVIEW} PRIVATE "-Wall" "-Wextra" "-Werror")
    # Sanitizer builds would only report Qt's own leaks and races, it isn't instrumented
    target_compile_options(${WEBVIEW} PRIVATE "-fno-sanitize=all")
    target_link_options(${WEBVIEW} PRIVATE "-fno-sanitize=all")
    target_link_libraries(${WEBVIEW} Qt6::Widgets Qt6::Network Qt6::WebEngineWidgets Qt6::WebChannel)
    file(GLOB webview_icon_font CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/materialdesignicons-webfont.*.?tf")
    set(webview_resources
        "${CMAKE_CURRENT_SOURCE_DIR}/browser/integrated.js"
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/icon.png"
        "${webview_icon_font}"
    )
    set_source_files_properties("${webview_icon_font}" PROPERTIES QT_RESOURCE_ALIAS icons.ttf)
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/browser/integrated.js" PROPERTIES QT_RESOURCE_ALIAS integrated.js)
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/icon.png" PROPERTIES QT_RESOURCE_ALIAS icon.png)
    qt_add_resources(${WEBVIEW} webview PREFIX /webview FILES ${webview_resources})
    add_dependencies(${PROJECT_NAME} ${WEBVIEW})
    add_dependencies(${TESTS} ${WEBVIEW})
    target_compile_definitions(${TESTS} PRIVATE TEST_WEBVIEW_EXE="$<TARGET_FILE:${WEBVIEW}>")
    # Shown in the About popup
    set_property(SOURCE src/gui/ui/components/about.c APPEND PROPERTY COMPILE_DEFINITIONS WEBVIEW_QT_VERSION="${Qt6_VERSION}")
else()
    message(STATUS "Qt6 WebEngine not found, the integrated browser won't be built")
endif()
# Where the app looks for them (app_browser_extensions_dir()), like in the package
foreach(browser_zip chrome.zip firefox.zip)
    configure_file("browser/${browser_zip}" "browser/${browser_zip}" COPYONLY)
endforeach()

include(cmake/dist.cmake)

# Run targets
add_custom_target(run
    COMMAND ./${PROJECT_NAME} "$<$<CONFIG:Debug>:--log-level=debug>"
    DEPENDS ${PROJECT_NAME}
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    USES_TERMINAL
    COMMAND_EXPAND_LISTS
)
add_custom_target(gdb
    COMMAND gdb -q ./${PROJECT_NAME}
    DEPENDS ${PROJECT_NAME}
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    USES_TERMINAL
)

# Format sources
add_custom_target(
    format
    DEPENDS basis-format c7zip-format dcimgui-format plat-format shlex-format
    COMMAND clang-format -i -- ${sources} ${test_sources} ${webview_sources}
)
# Check that formatting is correct
add_custom_target(
    lint
    DEPENDS basis-lint c7zip-lint dcimgui-lint plat-lint shlex-lint
    COMMAND clang-format -n -Werror -- ${sources} ${test_sources} ${webview_sources}
)
