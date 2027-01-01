# Packaging: -t stage installs into <build>/stage to run from there, -t dist installs a stripped
# copy into <build>/dist and zips it as <build>/F95Checker-<OS>-<arch>.zip. The app is at the
# root with its license and icons for shortcuts, the browser extensions in browser/, the webview in
# webview/ with what it needs, licenses in licenses/.
# With BUNDLE_RUNTIME (on in the toolchain container) the webview gets Qt and the other libraries a
# typical desktop may lack, otherwise it uses the system's like a distro package would.

if(DEFINED ENV{BUNDLE_RUNTIME})
    set(bundle_runtime_default "$ENV{BUNDLE_RUNTIME}")
else()
    set(bundle_runtime_default OFF)
endif()
option(BUNDLE_RUNTIME "Bundle the libraries the webview needs" ${bundle_runtime_default})

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(dist_os "macOS")
else()
    set(dist_os "${CMAKE_SYSTEM_NAME}")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    set(dist_arch "x64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    set(dist_arch "arm64")
else()
    set(dist_arch "${CMAKE_SYSTEM_PROCESSOR}")
endif()
set(DIST_FILE "${PROJECT_NAME}-${dist_os}-${dist_arch}.zip")

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION .)
install(FILES LICENSE LICENSE.EXCEPTION DESTINATION .)
set(dist_icons resources/icons/icon.png)
if(WIN32)
    list(APPEND dist_icons resources/icons/icon.ico)
elseif(APPLE)
    list(APPEND dist_icons resources/icons/icon.icns)
endif()
install(FILES ${dist_icons} DESTINATION .)
install(FILES browser/chrome.zip browser/firefox.zip DESTINATION browser)
list(TRANSFORM dist_icons REPLACE "^.*/" "")
set(dist_entries ${PROJECT_NAME} LICENSE LICENSE.EXCEPTION ${dist_icons} browser licenses)

if(WEBVIEW)
    install(TARGETS ${WEBVIEW} RUNTIME DESTINATION webview)
    list(APPEND dist_entries webview)
    if(BUNDLE_RUNTIME)
        string(TOLOWER "${CMAKE_SYSTEM_NAME}" dist_system)
        include("${CMAKE_CURRENT_LIST_DIR}/dist-${dist_system}.cmake")
    else()
        set_target_properties(${WEBVIEW} PROPERTIES INSTALL_RPATH_USE_LINK_PATH ON)
    endif()
endif()

# Everything linked or embedded into the app, in licenses/<name>/
function(dist_license name)
    list(TRANSFORM ARGN PREPEND "${CMAKE_SOURCE_DIR}/")
    install(FILES ${ARGN} DESTINATION "licenses/${name}")
endfunction()
dist_license(${PROJECT_NAME} LICENSE LICENSE.EXCEPTION)
dist_license(7-Zip lib/c7zip/7zip/DOC/License.txt lib/c7zip/7zip/DOC/copying.txt)
dist_license(argtable3 lib/argtable3/LICENSE)
dist_license(basis_universal lib/basis/basisu/LICENSE lib/basis/basisu/NOTICE)
dist_license(curl lib/curl/COPYING)
dist_license(cwalk lib/plat/lib/cwalk/LICENSE.md)
dist_license(dav1d lib/dav1d/COPYING)
dist_license(dear_bindings lib/dcimgui/dear_bindings/LICENSE.txt)
dist_license(dear_imgui lib/dcimgui/imgui/LICENSE.txt)
dist_license(FreeType lib/freetype/LICENSE.TXT lib/freetype/docs/FTL.TXT)
dist_license(JetBrainsMono resources/fonts/licenses/JetBrainsMono.txt)
dist_license(json-c lib/json-c/COPYING)
dist_license(Karla resources/fonts/licenses/Karla.txt)
dist_license(lexbor lib/lexbor/LICENSE lib/lexbor/NOTICE)
dist_license(libavif lib/libavif/LICENSE)
dist_license(libpng lib/libpng/LICENSE)
dist_license(libwebp lib/libwebp/COPYING lib/libwebp/PATENTS)
dist_license(libyuv lib/libyuv/LICENSE lib/libyuv/PATENTS)
dist_license(M*LIB lib/plat/lib/mlib/LICENSE)
dist_license(MaterialDesignIcons
    resources/fonts/licenses/MaterialDesignIcons.txt
    resources/fonts/licenses/MaterialDesignIcons-Apache-2.0.txt
)
dist_license(NotoSans resources/fonts/licenses/NotoSans.txt)
dist_license(plat lib/plat/LICENSE)
dist_license(SDL3 lib/sdl3/LICENSE.txt)
dist_license(SDL3_image lib/sdl3_image/LICENSE.txt)
dist_license(shlex lib/shlex/shlex_cpp/LICENSE)
dist_license(SQLite lib/sqlite3/LICENSE)
dist_license(SVT-AV1 lib/svt-av1/LICENSE.md lib/svt-av1/LICENSE-BSD2.md lib/svt-av1/PATENTS.md)
dist_license(wolfSSL lib/wolfssl/COPYING)
dist_license(zlib lib/zlib/LICENSE)
dist_license(zstd lib/basis/basisu/zstd/LICENSE)

# Rebuilds the zips in browser/ from their sources, they're committed along with the changes
add_custom_target(browser-dist
    COMMAND "${Python_EXECUTABLE}" tools/browser/dist.py
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    USES_TERMINAL
)

add_custom_target(stage
    COMMAND "${CMAKE_COMMAND}" --install . --prefix stage
    DEPENDS ${PROJECT_NAME}
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    USES_TERMINAL
)
# From scratch, so nothing left over from earlier builds ends up in it
add_custom_target(dist
    COMMAND "${CMAKE_COMMAND}" -E rm -rf dist "${DIST_FILE}"
    COMMAND "${CMAKE_COMMAND}" --install . --prefix dist --strip
    COMMAND "${CMAKE_COMMAND}" -E chdir dist
        "${CMAKE_COMMAND}" -E tar cf "../${DIST_FILE}" --format=zip -- ${dist_entries}
    DEPENDS ${PROJECT_NAME}
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    USES_TERMINAL
)
# Before installing, so the package has zips of the current sources
add_dependencies(dist browser-dist)
