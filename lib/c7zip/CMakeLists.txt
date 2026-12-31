set(SEVENZIP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/7zip")

file(GLOB sevenzip_c_sources CONFIGURE_DEPENDS "${SEVENZIP_DIR}/C/*.c")
file(GLOB_RECURSE sevenzip_cpp_7zip_archive_sources CONFIGURE_DEPENDS "${SEVENZIP_DIR}/CPP/7zip/Archive/*.cpp")
file(GLOB_RECURSE sevenzip_cpp_7zip_common_sources CONFIGURE_DEPENDS "${SEVENZIP_DIR}/CPP/7zip/Common/*.cpp")
file(GLOB_RECURSE sevenzip_cpp_7zip_compress_sources CONFIGURE_DEPENDS "${SEVENZIP_DIR}/CPP/7zip/Compress/*.cpp")
file(GLOB_RECURSE sevenzip_cpp_7zip_crypto_sources CONFIGURE_DEPENDS "${SEVENZIP_DIR}/CPP/7zip/Crypto/*.cpp")
file(GLOB_RECURSE sevenzip_cpp_common_sources CONFIGURE_DEPENDS "${SEVENZIP_DIR}/CPP/Common/*.cpp")
set(
    sevenzip_cpp_windows_sources
    "${SEVENZIP_DIR}/CPP/Windows/ErrorMsg.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/FileDir.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/FileFind.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/FileIO.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/FileLink.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/FileName.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/PropVariant.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/PropVariantConv.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/PropVariantUtils.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/Synchronization.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/System.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/SystemInfo.cpp"
    "${SEVENZIP_DIR}/CPP/Windows/TimeUtils.cpp"
)
set(
    sevenzip_cpp_7zip_ui_sources
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/ArchiveExtractCallback.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/ArchiveOpenCallback.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/Bench.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/DefaultName.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/EnumDirItems.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/Extract.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/ExtractingFilePath.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/HashCalc.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/LoadCodecs.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/OpenArchive.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/PropIDUtils.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/SetProperties.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Common/SortUtils.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Console/ConsoleClose.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Console/ExtractCallbackConsole.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Console/List.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Console/OpenCallbackConsole.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Console/PercentPrinter.cpp"
    "${SEVENZIP_DIR}/CPP/7zip/UI/Console/UserInputUtils.cpp"
)

set(sevenzip_sources)
foreach(
    sevenzip_source IN ITEMS
    ${sevenzip_c_sources}
    ${sevenzip_cpp_7zip_archive_sources}
    ${sevenzip_cpp_7zip_common_sources}
    ${sevenzip_cpp_7zip_compress_sources}
    ${sevenzip_cpp_7zip_crypto_sources}
    ${sevenzip_cpp_common_sources}
    ${sevenzip_cpp_windows_sources}
    ${sevenzip_cpp_7zip_ui_sources}
)
    if(sevenzip_source MATCHES "[/\\](Archive|Dll)Exports[^/\\]*.cpp")
        continue()
    endif()
    list(APPEND sevenzip_sources "${sevenzip_source}")
endforeach()

set(
    c7zip_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/c7zip.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/c7zip.h"
)

set(sources "${sevenzip_sources}" "${c7zip_sources}")

add_library(c7zip OBJECT "${sources}")
target_compile_options(
    c7zip PRIVATE
    "-D_REENTRANT"
    "-D_FILE_OFFSET_BITS=64"
    "-D_LARGEFILE_SOURCE"
)
target_include_directories(
    c7zip PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${SEVENZIP_DIR}"
)

add_custom_target(
    c7zip-format
    COMMAND clang-format -i -- ${c7zip_sources}
)
add_custom_target(
    c7zip-lint
    COMMAND clang-format -n -Werror -- ${c7zip_sources}
)
