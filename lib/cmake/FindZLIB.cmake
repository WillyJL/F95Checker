# Resolve find_package(ZLIB) in vendored libraries to the vendored zlib instead of the system one
if(NOT TARGET zlibstatic)
    message(FATAL_ERROR "Vendored zlib must be added before libraries that use it")
endif()
if(NOT TARGET ZLIB::ZLIB)
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
endif()
set(ZLIB_FOUND TRUE)
set(ZLIB_LIBRARIES ZLIB::ZLIB)
# Plain paths, libpng also uses them outside of targets to generate its config
get_target_property(zlib_source_dir zlibstatic SOURCE_DIR)
get_target_property(zlib_binary_dir zlibstatic BINARY_DIR)
set(ZLIB_INCLUDE_DIRS "${zlib_binary_dir}" "${zlib_source_dir}")
