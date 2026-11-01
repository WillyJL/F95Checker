# Install requirements
add_custom_command(
    OUTPUT python-requirements
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/requirements.txt"
    COMMAND "${Python_EXECUTABLE}" -m pip --disable-pip-version-check install -U -r "${CMAKE_CURRENT_SOURCE_DIR}/requirements.txt"
    COMMAND "${CMAKE_COMMAND}" -E touch python-requirements
    COMMENT "Installing python requirements for icons"
)

# Find icons
file(GLOB icons CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/resources/icons/*.png")
set(sources)
set(header "#pragma once\n\n")

# Process icons
foreach(icon_src IN LISTS icons)
    get_filename_component(icon_name "${icon_src}" NAME_WE)
    string(REGEX REPLACE "[^A-Za-z0-9_]" "_" icon_symbol "${icon_name}")
    string(TOLOWER "${icon_symbol}" icon_symbol)
    set(icon_symbol "icon_${icon_symbol}")
    set(icon_dst "${CMAKE_CURRENT_BINARY_DIR}/${icon_symbol}.c")
    # Generate binaries
    add_custom_command(
        OUTPUT "${icon_dst}"
        COMMAND "${Python_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/icon.py" "${icon_src}" "${icon_symbol}" "${icon_dst}"
        DEPENDS python-requirements
                "${CMAKE_CURRENT_SOURCE_DIR}/icon.py"
                "${icon_src}"
        COMMENT "Generating embedded icon ${icon_name}"
    )
    # Append declaration
    string(CONCAT header "${header}" "extern const unsigned int ${icon_symbol}_width;\n")
    string(CONCAT header "${header}" "extern const unsigned int ${icon_symbol}_height;\n")
    string(CONCAT header "${header}" "extern const unsigned char ${icon_symbol}_pixels[];\n\n")
    # Add sources
    list(APPEND sources "${icon_dst}")
endforeach()

# Write generated header
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/icons.h" "${header}")
list(APPEND sources "${CMAKE_CURRENT_BINARY_DIR}/icons.h")

# Build as static library
add_library(icons STATIC "${sources}")

# Include paths to use and propagate
target_include_directories(icons PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
