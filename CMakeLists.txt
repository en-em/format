cmake_minimum_required(VERSION 3.16)

project(format VERSION 0.4.0
    DESCRIPTION "A Python-style formatting library for C"
    LANGUAGES C
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

if(MSVC)
    add_compile_options(/W4 /WX)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

add_library(format STATIC
    src/format.c
    src/print.c
    src/float_locale.c
    src/locale_context.c
)
add_library(format::format ALIAS format)
set_target_properties(format PROPERTIES EXPORT_NAME format)
target_include_directories(format
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_features(format PUBLIC c_std_11)

# Install the library and only its public headers.
install(TARGETS format
    EXPORT formatTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/format
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(EXPORT formatTargets
    FILE formatTargets.cmake
    NAMESPACE format::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/format
)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/formatConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/formatConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/format
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/formatConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/formatConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/formatConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/format
)

option(FORMAT_BUILD_TESTS "Build format tests" ON)
if(FORMAT_BUILD_TESTS)
    enable_testing()

    add_executable(format_public_api_test tests/test_public_api.c)
    target_link_libraries(format_public_api_test PRIVATE format)
    add_test(NAME format_public_api COMMAND format_public_api_test)

    add_executable(format_print_test tests/test_print.c)
    target_link_libraries(format_print_test PRIVATE format)
    add_test(NAME format_print COMMAND format_print_test)

    # Keep the documented public-API example compiling and runnable in CI.
    add_executable(format_basic_example examples/basic.c)
    target_link_libraries(format_basic_example PRIVATE format)
    add_test(NAME format_basic_example COMMAND format_basic_example)
    set_tests_properties(format_print PROPERTIES TIMEOUT 30)

    add_executable(format_test tests/test_format.c)
    target_include_directories(format_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(format_test PRIVATE format)
    add_test(NAME format_core COMMAND format_test)

    # Verify that an installed package can be consumed by an independent
    # project using find_package() and the exported format::format target.
    add_test(NAME format_package_install
        COMMAND ${CMAKE_COMMAND}
            -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
            -DGENERATOR=${CMAKE_GENERATOR}
            -DGENERATOR_PLATFORM=${CMAKE_GENERATOR_PLATFORM}
            -DGENERATOR_TOOLSET=${CMAKE_GENERATOR_TOOLSET}
            -DCONFIG=$<CONFIG>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/package_install_test.cmake
    )

    # Prevent a broken test from hanging CI indefinitely.
    set_tests_properties(format_public_api format_core format_package_install
        format_basic_example PROPERTIES TIMEOUT 60)
endif()

# Documentation is generated only by the explicit format_docs target.
# Doxygen is optional for normal builds and is required only to run that target.
find_package(Doxygen QUIET)
if(DOXYGEN_FOUND)
    configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/Doxyfile.in
        ${CMAKE_CURRENT_BINARY_DIR}/Doxyfile
        @ONLY
    )
    add_custom_target(format_docs
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/doxygen
        COMMAND ${DOXYGEN_EXECUTABLE} ${CMAKE_CURRENT_BINARY_DIR}/Doxyfile
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        COMMENT "Generating API documentation with Doxygen"
        VERBATIM
    )
else()
    message(STATUS "Doxygen not found; the format_docs target is unavailable")
endif()
