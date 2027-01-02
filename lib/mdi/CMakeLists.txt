# Generate MaterialDesignIcons mapping
file(GLOB mdi_font CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/resources/fonts/materialdesignicons-webfont.*.?tf")
get_filename_component(mdi_name "${mdi_font}" NAME_WE)
add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/mdi.h" "${CMAKE_CURRENT_BINARY_DIR}/mdi.c"
    COMMAND "${Python_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/mdi.py" "${mdi_font}" "${CMAKE_CURRENT_BINARY_DIR}/mdi.h" "${CMAKE_CURRENT_BINARY_DIR}/mdi.c"
    DEPENDS "${mdi_font}" "${CMAKE_CURRENT_SOURCE_DIR}/mdi.py"
    COMMENT "Generating icon mapping for ${mdi_name}"
)

# Build as static library, with the font itself embedded
add_library(mdi STATIC "${CMAKE_CURRENT_BINARY_DIR}/mdi.h" "${CMAKE_CURRENT_BINARY_DIR}/mdi.c" "${CMAKE_CURRENT_SOURCE_DIR}/font.c")
target_compile_definitions(mdi PRIVATE "MDI_FONT=\"${mdi_font}\"")

# Include paths to use and propagate
target_include_directories(mdi PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
