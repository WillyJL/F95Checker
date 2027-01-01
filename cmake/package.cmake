# Packaging: -t stage installs into <build>/stage to run from there, -t dist installs a stripped
# copy into <build>/package and zips it as <build>/F95Checker-<OS>-<arch>.zip. The app is at the
# root, the webview in webview/ with what it needs, licenses in licenses/.
# With BUNDLE_RUNTIME (on in the toolchain container) the webview gets Qt and the other libraries a
# typical desktop may lack, otherwise it uses the system's like a distro package would.

if(DEFINED ENV{BUNDLE_RUNTIME})
    set(bundle_runtime_default "$ENV{BUNDLE_RUNTIME}")
else()
    set(bundle_runtime_default OFF)
endif()
option(BUNDLE_RUNTIME "Bundle the libraries the webview needs" ${bundle_runtime_default})

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(package_os "macOS")
else()
    set(package_os "${CMAKE_SYSTEM_NAME}")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    set(package_arch "x64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    set(package_arch "arm64")
else()
    set(package_arch "${CMAKE_SYSTEM_PROCESSOR}")
endif()
set(PACKAGE_FILE "${PROJECT_NAME}-${package_os}-${package_arch}.zip")

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION .)
set(package_entries ${PROJECT_NAME} licenses)

if(WEBVIEW)
    install(TARGETS ${WEBVIEW} RUNTIME DESTINATION webview)
    list(APPEND package_entries webview)
    if(BUNDLE_RUNTIME)
        string(TOLOWER "${CMAKE_SYSTEM_NAME}" package_system)
        include("${CMAKE_CURRENT_LIST_DIR}/package-${package_system}.cmake")
    else()
        set_target_properties(${WEBVIEW} PROPERTIES INSTALL_RPATH_USE_LINK_PATH ON)
    endif()
endif()

# Everything linked or embedded into the app, in licenses/<name>/
function(package_license name)
    list(TRANSFORM ARGN PREPEND "${CMAKE_SOURCE_DIR}/")
    install(FILES ${ARGN} DESTINATION "licenses/${name}")
endfunction()
package_license(${PROJECT_NAME} LICENSE LICENSE.EXCEPTION)
package_license(7-Zip lib/c7zip/7zip/DOC/License.txt lib/c7zip/7zip/DOC/copying.txt)
package_license(argtable3 lib/argtable3/LICENSE)
package_license(basis_universal lib/basis/basisu/LICENSE lib/basis/basisu/NOTICE)
package_license(curl lib/curl/COPYING)
package_license(cwalk lib/plat/lib/cwalk/LICENSE.md)
package_license(dav1d lib/dav1d/COPYING)
package_license(dear_bindings lib/dcimgui/dear_bindings/LICENSE.txt)
package_license(dear_imgui lib/dcimgui/imgui/LICENSE.txt)
package_license(FreeType lib/freetype/LICENSE.TXT lib/freetype/docs/FTL.TXT)
package_license(JetBrainsMono resources/fonts/licenses/JetBrainsMono.txt)
package_license(json-c lib/json-c/COPYING)
package_license(Karla resources/fonts/licenses/Karla.txt)
package_license(lexbor lib/lexbor/LICENSE lib/lexbor/NOTICE)
package_license(libavif lib/libavif/LICENSE)
package_license(libpng lib/libpng/LICENSE)
package_license(libwebp lib/libwebp/COPYING lib/libwebp/PATENTS)
package_license(libyuv lib/libyuv/LICENSE lib/libyuv/PATENTS)
package_license(M*LIB lib/plat/lib/mlib/LICENSE)
package_license(MaterialDesignIcons
    resources/fonts/licenses/MaterialDesignIcons.txt
    resources/fonts/licenses/MaterialDesignIcons-Apache-2.0.txt
)
package_license(NotoSans resources/fonts/licenses/NotoSans.txt)
package_license(plat lib/plat/LICENSE)
package_license(SDL3 lib/sdl3/LICENSE.txt)
package_license(SDL3_image lib/sdl3_image/LICENSE.txt)
package_license(shlex lib/shlex/shlex_cpp/LICENSE)
package_license(SQLite lib/sqlite3/LICENSE)
package_license(SVT-AV1 lib/svt-av1/LICENSE.md lib/svt-av1/LICENSE-BSD2.md lib/svt-av1/PATENTS.md)
package_license(wolfSSL lib/wolfssl/COPYING)
package_license(zlib lib/zlib/LICENSE)
package_license(zstd lib/basis/basisu/zstd/LICENSE)

add_custom_target(stage
    COMMAND "${CMAKE_COMMAND}" --install . --prefix stage
    DEPENDS ${PROJECT_NAME}
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    USES_TERMINAL
)
# From scratch, so nothing left over from earlier builds ends up in it
add_custom_target(dist
    COMMAND "${CMAKE_COMMAND}" -E rm -rf package "${PACKAGE_FILE}"
    COMMAND "${CMAKE_COMMAND}" --install . --prefix package --strip
    COMMAND "${CMAKE_COMMAND}" -E chdir package
        "${CMAKE_COMMAND}" -E tar cf "../${PACKAGE_FILE}" --format=zip -- ${package_entries}
    DEPENDS ${PROJECT_NAME}
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    USES_TERMINAL
)
