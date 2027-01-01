# Install time part of package-linux.cmake: copies the libraries the webview, QtWebEngineProcess and
# the Qt plugins need into webview/lib, minus the ones every desktop has, with RUNPATHs so they find
# each other. Other libraries get their Debian copyright files in licenses/.

set(webview "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/webview")

set(exclude
    # glibc and the compiler runtime, a system that runs the rest has them. libstdc++ also must be
    # the system's, GL drivers loaded into the process may need a newer one than ours.
    "^ld-linux" "^libc\\.so" "^libm\\.so" "^libmvec\\.so" "^libdl\\.so" "^libpthread\\.so"
    "^librt\\.so" "^libresolv\\.so" "^libutil\\.so" "^libanl\\.so" "^libstdc\\+\\+\\.so"
    "^libgcc_s\\.so"
    # Graphics drivers and display servers, they must match the system's
    "^libGL" "^libEGL" "^libOpenGL" "^libgbm\\.so" "^libdrm\\.so" "^libvulkan\\.so" "^libX"
    "^libxcb" "^libxshmfence\\.so" "^libwayland-"
    # Part of every desktop, and stable
    "^libfontconfig\\.so" "^libfreetype\\.so" "^libasound\\.so" "^libdbus-1\\.so" "^libudev\\.so"
    "^libsystemd\\.so" "^libg(lib|io|object|module|thread)-2\\.0\\.so"
    # Also used by the system's libraries above and its GL drivers, which would get ours if we had
    # them and may need newer ones or ones built differently (Arch's mesa and fontconfig use expat's
    # 64-bit line number functions, Ubuntu's doesn't have them)
    "^libz\\.so" "^libexpat\\.so" "^libbrotli" "^libzstd\\.so"
)

# The parts of libxcb Qt's xcb plugin needs that GL drivers don't use, not every desktop has them
set(include "^libxcb-(cursor|ewmh|icccm|image|keysyms|render|render-util|shape|util|xkb)\\.so")

function(bundle_dependencies out)
    file(GET_RUNTIME_DEPENDENCIES
        ${ARGN}
        PRE_INCLUDE_REGEXES ${include}
        PRE_EXCLUDE_REGEXES ${exclude}
        RESOLVED_DEPENDENCIES_VAR resolved
        UNRESOLVED_DEPENDENCIES_VAR unresolved
    )
    if(unresolved)
        message(FATAL_ERROR "Couldn't find the libraries: ${unresolved}")
    endif()
    set(${out} ${resolved} PARENT_SCOPE)
endfunction()

# Copies under the name it's linked as, no symlinks since not every zip extractor handles them
function(bundle_library path destination runpath)
    get_filename_component(name "${path}" NAME)
    get_filename_component(real "${path}" REALPATH)
    set(target "${destination}/${name}")
    if(NOT "${real}" IS_NEWER_THAN "${target}")
        return()
    endif()
    message(STATUS "Bundling: ${target}")
    file(MAKE_DIRECTORY "${destination}")
    file(COPY_FILE "${real}" "${target}")
    if(NOT "${real}" MATCHES "^${bundle_qt_prefix}/")
        execute_process(
            COMMAND patchelf --set-rpath "${runpath}" "${target}"
            COMMAND_ERROR_IS_FATAL ANY
        )
        bundle_license("${real}")
    endif()
endfunction()

function(bundle_license path)
    # dpkg may know it by its path before /usr was merged
    string(REGEX REPLACE "^/usr/" "/" unmerged "${path}")
    foreach(candidate "${path}" "${unmerged}")
        execute_process(
            COMMAND dpkg-query -S "${candidate}"
            OUTPUT_VARIABLE owner
            RESULT_VARIABLE result
            ERROR_QUIET
        )
        if(result EQUAL 0)
            string(REGEX REPLACE "[:,].*" "" package "${owner}")
            file(INSTALL "/usr/share/doc/${package}/copyright"
                DESTINATION "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/licenses/${package}"
            )
            return()
        endif()
    endforeach()
    message(FATAL_ERROR "No package owns ${path}, can't find its license")
endfunction()

bundle_dependencies(libraries EXECUTABLES ${bundle_executables} MODULES ${bundle_modules})
foreach(library IN LISTS libraries)
    bundle_library("${library}" "${webview}/lib" "$ORIGIN")
endforeach()

# NSS loads its crypto modules at runtime from nss/ next to libnss3
list(FILTER libraries INCLUDE REGEX "/libnss3\\.so$")
get_filename_component(nss_dir "${libraries}" DIRECTORY)
file(GLOB nss_modules "${nss_dir}/nss/*.so")
bundle_dependencies(nss_libraries MODULES ${nss_modules})
foreach(library IN LISTS nss_modules)
    bundle_library("${library}" "${webview}/lib/nss" "$ORIGIN/..")
endforeach()
foreach(library IN LISTS nss_libraries)
    bundle_library("${library}" "${webview}/lib" "$ORIGIN")
endforeach()
