# Bundles Qt into webview/ in its own layout (lib, libexec, plugins, resources, translations) with
# qt.conf files pointing there, then the libraries it needs (see bundle-linux.cmake).

set(qt "${QT6_INSTALL_PREFIX}")
set(bundle_dir "${CMAKE_BINARY_DIR}/bundle")
set_target_properties(${WEBVIEW} PROPERTIES INSTALL_RPATH "$ORIGIN/lib")

file(WRITE "${bundle_dir}/qt.conf" "[Paths]\nPrefix = .\n")
file(WRITE "${bundle_dir}/libexec/qt.conf" "[Paths]\nPrefix = ..\n")
install(FILES "${bundle_dir}/qt.conf" DESTINATION webview)
install(FILES "${bundle_dir}/libexec/qt.conf" DESTINATION webview/libexec)
install(PROGRAMS "${qt}/${QT6_INSTALL_LIBEXECS}/QtWebEngineProcess" DESTINATION webview/libexec)

set(qt_resources
    icudtl.dat
    qtwebengine_devtools_resources.pak
    qtwebengine_resources.pak
    qtwebengine_resources_100p.pak
    qtwebengine_resources_200p.pak
    v8_context_snapshot.bin
)
list(TRANSFORM qt_resources PREPEND "${qt}/${QT6_INSTALL_DATA}/resources/")
install(FILES ${qt_resources} DESTINATION webview/resources)
# The app is English only
install(
    FILES "${qt}/${QT6_INSTALL_TRANSLATIONS}/qtwebengine_locales/en-US.pak"
    DESTINATION webview/translations/qtwebengine_locales
)

# X11 and Wayland with their GL and shell integrations, offscreen for tests, input methods, portal
# file dialogs, and TLS for QNetworkAccessManager (it loads the system's OpenSSL at runtime)
set(qt_plugins
    platforms/libqxcb.so
    platforms/libqwayland.so
    platforms/libqoffscreen.so
    xcbglintegrations/libqxcb-egl-integration.so
    xcbglintegrations/libqxcb-glx-integration.so
    platforminputcontexts/libcomposeplatforminputcontextplugin.so
    platforminputcontexts/libibusplatforminputcontextplugin.so
    platformthemes/libqxdgdesktopportal.so
    tls/libqopensslbackend.so
    tls/libqcertonlybackend.so
)
file(GLOB wayland_plugins RELATIVE "${qt}/${QT6_INSTALL_PLUGINS}"
    "${qt}/${QT6_INSTALL_PLUGINS}/wayland-*/*.so"
)
list(APPEND qt_plugins ${wayland_plugins})
set(qt_plugin_paths "")
foreach(plugin IN LISTS qt_plugins)
    get_filename_component(plugin_dir "${plugin}" DIRECTORY)
    set(plugin_path "${qt}/${QT6_INSTALL_PLUGINS}/${plugin}")
    install(FILES "${plugin_path}" DESTINATION "webview/plugins/${plugin_dir}")
    list(APPEND qt_plugin_paths "${plugin_path}")
endforeach()

# Qt's binaries are LGPLv3, its SBOMs list what Qt and Chromium include and under which licenses
file(GLOB qt_sboms "${qt}/sbom/qt*.spdx")
set(qt_modules qtbase qtdeclarative qtpositioning qtwayland qtwebchannel qtwebengine)
list(JOIN qt_modules "|" qt_modules)
list(FILTER qt_sboms INCLUDE REGEX "/(${qt_modules})-[^/]*\\.spdx$")
# The ones listing every source file are far bigger and add nothing about the binaries
list(FILTER qt_sboms EXCLUDE REGEX "\\.source\\.spdx$")
file(WRITE "${bundle_dir}/Qt/README.txt"
    "The webview uses Qt ${Qt6_VERSION} (https://www.qt.io) under the GNU LGPL version 3.\n"
    "Its source code is available at https://download.qt.io/official_releases/qt/\n"
)
install(
    FILES
        "${bundle_dir}/Qt/README.txt"
        /usr/share/common-licenses/LGPL-3
        /usr/share/common-licenses/GPL-3
        ${qt_sboms}
    DESTINATION licenses/Qt
)

install(CODE "
    set(bundle_executables
        \"$<TARGET_FILE:${WEBVIEW}>\"
        \"${qt}/${QT6_INSTALL_LIBEXECS}/QtWebEngineProcess\"
    )
    set(bundle_modules \"${qt_plugin_paths}\")
    set(bundle_qt_prefix \"${qt}\")
")
install(SCRIPT "${CMAKE_CURRENT_LIST_DIR}/bundle-linux.cmake")
