# Only the encoder library, which includes the transcoder
set(BASISU_EXAMPLES OFF)
set(BASISU_ZSTD ON)
set(BASISU_OPENCL OFF)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    set(BASISU_SSE ON)
else()
    set(BASISU_SSE OFF)
endif()
add_subdirectory(basisu EXCLUDE_FROM_ALL)
target_compile_options(basisu_encoder PRIVATE "-Wno-unused-but-set-global" "-Wno-sign-compare")

set(basis_sources "${CMAKE_CURRENT_SOURCE_DIR}/basis.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/basis.h")
add_library(basis STATIC "${basis_sources}")
target_link_libraries(basis basisu_encoder)
set_target_properties(basis PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
# Must match how basisu was built
target_compile_options(basis PRIVATE "-fno-strict-aliasing")
if(BASISU_SSE)
    target_compile_options(basis PRIVATE "-msse4.1")
    target_compile_definitions(basis PRIVATE BASISU_SUPPORT_SSE=1)
else()
    target_compile_definitions(basis PRIVATE BASISU_SUPPORT_SSE=0)
endif()
target_compile_definitions(basis PRIVATE BASISD_SUPPORT_KTX2_ZSTD=1 BASISU_SUPPORT_ASTCENC=0)

add_custom_target(
    basis-format
    COMMAND clang-format -i -- ${basis_sources}
)
add_custom_target(
    basis-lint
    COMMAND clang-format -n -Werror -- ${basis_sources}
)
