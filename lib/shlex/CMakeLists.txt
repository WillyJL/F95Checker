set(shlexcpp_sources "${CMAKE_CURRENT_SOURCE_DIR}/shlex_cpp/shlex.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/shlex_cpp/shlex.h")
set(shlex_sources "${CMAKE_CURRENT_SOURCE_DIR}/shlex.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/shlex.h")
set(sources "${shlex_sources}" "${shlexcpp_sources}")

add_library(shlex STATIC "${sources}")
target_include_directories(shlex PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

add_custom_target(
    shlex-format
    COMMAND clang-format -i -- ${shlex_sources}
)
add_custom_target(
    shlex-lint
    COMMAND clang-format -n -Werror -- ${shlex_sources}
)
