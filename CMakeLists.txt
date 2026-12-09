cmake_minimum_required(VERSION 3.16)

project(format VERSION 0.1.0
    DESCRIPTION "A Python-style formatting library for C"
    LANGUAGES C
)

add_library(format INTERFACE)
target_include_directories(format INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(format INTERFACE c_std_11)

option(FORMAT_BUILD_TESTS "Build format tests" ON)
if(FORMAT_BUILD_TESTS)
    enable_testing()
    add_executable(format_public_api_test tests/test_public_api.c)
    target_link_libraries(format_public_api_test PRIVATE format)
    add_test(NAME format_public_api COMMAND format_public_api_test)
endif()
