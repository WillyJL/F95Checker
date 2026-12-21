# Separate directory because enable_testing() reserves the "test" target name in the directory that
# calls it, and the built-in target doesn't build the tests before running them
enable_testing()
foreach(test_source ${test_sources})
    get_filename_component(suite "${test_source}" NAME_WE)
    if(test_source MATCHES "\\.c$" AND NOT suite STREQUAL "main")
        add_test(NAME ${PROJECT_NAME}.${suite} COMMAND ${TESTS} ${suite})
    endif()
endforeach()

# Run plat tests together with ours
set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${CMAKE_BINARY_DIR}/lib/plat/tests/CTestTestfile.cmake")
