# Install requirements
add_custom_command(
    OUTPUT python-requirements
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/dear_bindings/requirements.txt"
    COMMAND "${Python_EXECUTABLE}" -m pip --disable-pip-version-check install -U -r "${CMAKE_CURRENT_SOURCE_DIR}/dear_bindings/requirements.txt"
    COMMAND "${CMAKE_COMMAND}" -E touch python-requirements
    COMMENT "Installing python requirements for dear_bindings"
)

# Condigure bindings generation
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/imgui")
set(DCIMGUI_DIR "${CMAKE_CURRENT_BINARY_DIR}")
set(DCIMGUI_BACKENDS sdl3 sdlgpu3)
set(DEARBINDINGS_ARG --replace-prefix cIm=Im --replace-prefix CIM=IM --imconfig-path "${CMAKE_CURRENT_SOURCE_DIR}/dcimconfig.h" --emit-combined-json-metadata)
set(DEARBINDINGS_CMD "${Python_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/dear_bindings/dear_bindings.py" "${DEARBINDINGS_ARG}")
if(WIN32)
    set(DEVNULL "NUL")
else()
    set(DEVNULL "/dev/null")
endif()

# Library
set(dcimgui_sources "${DCIMGUI_DIR}/dcimgui.cpp" "${DCIMGUI_DIR}/dcimgui.h")
set(dcimgui_internal_sources "${DCIMGUI_DIR}/dcimgui_internal.cpp" "${DCIMGUI_DIR}/dcimgui_internal.h")
# Generate bindings
add_custom_command(
    OUTPUT ${dcimgui_sources}
    COMMAND ${DEARBINDINGS_CMD} -o "${DCIMGUI_DIR}/dcimgui" "${IMGUI_DIR}/imgui.h" > ${DEVNULL}
    DEPENDS python-requirements
            "${IMGUI_DIR}/imgui.h"
    COMMENT "Generating dcimgui bindings for imgui.h"
)
add_custom_command(
    OUTPUT ${dcimgui_internal_sources}
    COMMAND ${DEARBINDINGS_CMD} -o "${DCIMGUI_DIR}/dcimgui_internal" --include "${IMGUI_DIR}/imgui.h" "${IMGUI_DIR}/imgui_internal.h" > ${DEVNULL}
    DEPENDS python-requirements
            "${IMGUI_DIR}/imgui_internal.h" "${IMGUI_DIR}/imgui.h"
    COMMENT "Generating dcimgui bindings for imgui_internal.h"
)
# FreeType loader, dear_bindings has no template for it so ours is added to a copy of its own
set(DEARBINDINGS_TEMPLATES "${CMAKE_CURRENT_BINARY_DIR}/templates")
file(GLOB dearbindings_templates CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/dear_bindings/src/templates/*" "${CMAKE_CURRENT_SOURCE_DIR}/templates/*")
file(COPY ${dearbindings_templates} DESTINATION "${DEARBINDINGS_TEMPLATES}")
set(dcimgui_freetype_sources "${DCIMGUI_DIR}/dcimgui_freetype.cpp" "${DCIMGUI_DIR}/dcimgui_freetype.h")
add_custom_command(
    OUTPUT ${dcimgui_freetype_sources}
    COMMAND ${DEARBINDINGS_CMD} --backend -t "${DEARBINDINGS_TEMPLATES}" -o "${DCIMGUI_DIR}/dcimgui_freetype" "${IMGUI_DIR}/misc/freetype/imgui_freetype.h" > ${DEVNULL}
    DEPENDS python-requirements
            "${IMGUI_DIR}/misc/freetype/imgui_freetype.h" "${IMGUI_DIR}/imgui.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/templates/imgui_freetype-header-template.cpp"
    COMMENT "Generating dcimgui bindings for imgui_freetype.h"
)
set(imgui_freetype_sources "${IMGUI_DIR}/misc/freetype/imgui_freetype.cpp" "${IMGUI_DIR}/misc/freetype/imgui_freetype.h")
# Add sources
file(GLOB imgui_sources CONFIGURE_DEPENDS "${IMGUI_DIR}/*.cpp" "${IMGUI_DIR}/*.h")
set(sources "${dcimgui_sources}" "${dcimgui_internal_sources}" "${dcimgui_freetype_sources}" "${imgui_sources}" "${imgui_freetype_sources}" "${CMAKE_CURRENT_SOURCE_DIR}/dcimgui_log.c" "${CMAKE_CURRENT_SOURCE_DIR}/dcimgui_assert.c")

# Backends
foreach(backend IN ITEMS ${DCIMGUI_BACKENDS})
    set(backend_dst "${DCIMGUI_DIR}/backends/dcimgui_impl_${backend}")
    set(backend_src "${IMGUI_DIR}/backends/imgui_impl_${backend}")
    # Generate bindings
    add_custom_command(
        OUTPUT "${backend_dst}.cpp" "${backend_dst}.h"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${DCIMGUI_DIR}/backends"
        COMMAND ${DEARBINDINGS_CMD} --backend -o "${backend_dst}" "${backend_src}.h" > ${DEVNULL}
        DEPENDS python-requirements
                "${backend_src}.h" "${IMGUI_DIR}/imgui.h"
        COMMENT "Generating dcimgui bindings for backends/imgui_impl_${backend}.h"
    )
    # Add sources
    list(APPEND sources "${backend_dst}.cpp" "${backend_dst}.h")
    list(APPEND sources "${backend_src}.cpp" "${backend_src}.h")
endforeach()

# Build as static library
add_library(dcimgui STATIC "${sources}")
SET_TARGET_PROPERTIES(dcimgui PROPERTIES LINKER_LANGUAGE C)

# Include paths to use and propagate
target_include_directories(dcimgui PUBLIC "${DCIMGUI_DIR}" "${DCIMGUI_DIR}/backends")
target_include_directories(dcimgui PUBLIC "${IMGUI_DIR}" "${IMGUI_DIR}/backends" "${IMGUI_DIR}/misc/freetype")

# Custom imconfig.h
target_compile_definitions(dcimgui PUBLIC IMGUI_USER_CONFIG="dcimgui/dcimconfig.h")

add_custom_target(
    dcimgui-format
    COMMAND clang-format -i -- "${CMAKE_CURRENT_SOURCE_DIR}/dcimconfig.h" "${CMAKE_CURRENT_SOURCE_DIR}/dcimgui_log.c" "${CMAKE_CURRENT_SOURCE_DIR}/dcimgui_assert.c"
)
add_custom_target(
    dcimgui-lint
    COMMAND clang-format -n -Werror -- "${CMAKE_CURRENT_SOURCE_DIR}/dcimconfig.h" "${CMAKE_CURRENT_SOURCE_DIR}/dcimgui_log.c" "${CMAKE_CURRENT_SOURCE_DIR}/dcimgui_assert.c"
)
