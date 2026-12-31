# Build the font generator
add_executable(imgui_font_gen "${CMAKE_SOURCE_DIR}/lib/dcimgui/imgui/misc/fonts/binary_to_compressed_c.cpp")

# Find fonts
file(GLOB fonts CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/resources/fonts/*.?tf")
set(sources)
set(header "#pragma once\n\n")

# Process fonts
foreach(font_src IN LISTS fonts)
    get_filename_component(font_name "${font_src}" NAME_WE)
    string(REGEX REPLACE "[^A-Za-z0-9_]" "_" font_symbol "${font_name}")
    string(TOLOWER "${font_symbol}" font_symbol)
    set(font_symbol "font_${font_symbol}")
    set(font_dst "${CMAKE_CURRENT_BINARY_DIR}/${font_symbol}.c")
    # The icons are also served as is to the browser extensions
    if(font_symbol STREQUAL "font_materialdesignicons_webfont")
        set(font_flags -nocompress)
        set(font_suffix "")
    else()
        set(font_flags)
        set(font_suffix "compressed_")
    endif()
    # Generate binaries
    add_custom_command(
        OUTPUT "${font_dst}"
        COMMAND imgui_font_gen -u8 -nostatic ${font_flags} "${font_src}" "${font_symbol}" > "${font_dst}"
        DEPENDS imgui_font_gen
                "${font_src}"
        COMMENT "Generating embedded font ${font_name}"
    )
    # Append declaration
    string(CONCAT header "${header}" "extern const unsigned int ${font_symbol}_${font_suffix}size;\n")
    string(CONCAT header "${header}" "extern const unsigned char ${font_symbol}_${font_suffix}data[];\n\n")
    # Add sources
    list(APPEND sources "${font_dst}")
endforeach()

# Write generated header
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/fonts.h" "${header}")
list(APPEND sources "${CMAKE_CURRENT_BINARY_DIR}/fonts.h")

# Generate MaterialDesignIcons mapping
file(GLOB mdi_font CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/resources/fonts/materialdesignicons-webfont.*.?tf")
get_filename_component(mdi_name "${mdi_font}" NAME_WE)
add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/mdi.h" "${CMAKE_CURRENT_BINARY_DIR}/mdi.c"
    COMMAND "${Python_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/mdi.py" "${mdi_font}" "${CMAKE_CURRENT_BINARY_DIR}/mdi.h" "${CMAKE_CURRENT_BINARY_DIR}/mdi.c"
    DEPENDS "${mdi_font}" "${CMAKE_CURRENT_SOURCE_DIR}/mdi.py"
    COMMENT "Generating icon mapping for ${mdi_name}"
)
list(APPEND sources "${CMAKE_CURRENT_BINARY_DIR}/mdi.h" "${CMAKE_CURRENT_BINARY_DIR}/mdi.c")

# Build as static library
add_library(fonts STATIC "${sources}")

# Include paths to use and propagate
target_include_directories(fonts PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
