cmake_minimum_required(VERSION 3.16)

project(format VERSION 0.1.0
    DESCRIPTION "A Python-style formatting library for C"
    LANGUAGES C
)

if(MSVC)
    add_compile_options(/W4 /WX)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

add_library(format STATIC
    src/format.c
    src/print.c
    src/float_locale.c
)
target_include_directories(format
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_features(format PUBLIC c_std_11)


option(FORMAT_BUILD_TESTS "Build format tests" ON)
if(FORMAT_BUILD_TESTS)
    enable_testing()

    add_executable(format_public_api_test tests/test_public_api.c)
    target_link_libraries(format_public_api_test PRIVATE format)
    add_test(NAME format_public_api COMMAND format_public_api_test)

    add_executable(format_print_test tests/test_print.c)
    target_link_libraries(format_print_test PRIVATE format)
    add_test(NAME format_print COMMAND format_print_test)
    set_tests_properties(format_print PROPERTIES TIMEOUT 30)

    add_executable(format_test tests/test_format.c)
    target_include_directories(format_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(format_test PRIVATE format)
    add_test(NAME format_core COMMAND format_test)

    # Prevent a broken test from hanging CI indefinitely.
    set_tests_properties(format_public_api format_core PROPERTIES TIMEOUT 30)
endif()
