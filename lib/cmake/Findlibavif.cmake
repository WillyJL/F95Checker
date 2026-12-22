# Resolve find_package(libavif) in vendored libraries to the vendored libavif instead of the system one
if(NOT TARGET avif)
    message(FATAL_ERROR "Vendored libavif must be added before libraries that use it")
endif()
set(libavif_FOUND TRUE)
