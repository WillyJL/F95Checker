# Find icons
file(GLOB icons CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/resources/icons/*.png")
set(source "#include \"icons.h\"\n\n")
set(header "#pragma once\n\n")

# Embed the PNG files as they are, the app decodes them at startup
foreach(icon_src IN LISTS icons)
    get_filename_component(icon_name "${icon_src}" NAME_WE)
    string(REGEX REPLACE "[^A-Za-z0-9_]" "_" icon_symbol "${icon_name}")
    string(TOLOWER "${icon_symbol}" icon_symbol)
    set(icon_symbol "icon_${icon_symbol}")
    string(CONCAT source "${source}" "const unsigned char ${icon_symbol}_png[] = {\n#embed \"${icon_src}\"\n};\n")
    string(CONCAT source "${source}" "const unsigned int ${icon_symbol}_png_size = sizeof(${icon_symbol}_png);\n\n")
    string(CONCAT header "${header}" "extern const unsigned char ${icon_symbol}_png[];\n")
    string(CONCAT header "${header}" "extern const unsigned int ${icon_symbol}_png_size;\n\n")
endforeach()

# Only rewritten when the list of icons changes, the compiler tracks the embedded files
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/icons.c" CONTENT "${source}" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/icons.h" CONTENT "${header}" @ONLY)

# Build as static library
add_library(icons STATIC "${CMAKE_CURRENT_BINARY_DIR}/icons.c" "${CMAKE_CURRENT_BINARY_DIR}/icons.h")

# Include paths to use and propagate
target_include_directories(icons PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
