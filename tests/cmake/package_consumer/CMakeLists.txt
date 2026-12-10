cmake_minimum_required(VERSION 3.16)

project(format_package_consumer LANGUAGES C)

find_package(format 0.1.0 CONFIG REQUIRED)

add_executable(format_package_consumer main.c)
target_link_libraries(format_package_consumer PRIVATE format::format)
